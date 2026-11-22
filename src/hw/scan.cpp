#include "hw/scan.h"

#include <hardware/clocks.h>
#include <hardware/dma.h>
#include <hardware/pio.h>
#include <hardware/sync.h>

#include "hw/board.h"
#include "hw/scan.pio.h"

namespace hw {

namespace {

PIO const kPio = pio0;

// The DMA control channels read these: the start of the next pass of each stream.
const uint32_t* volatile g_data_ptr = nullptr;
const uint32_t* volatile g_timing_ptr = nullptr;

void claim(int& ch) {
  if (ch < 0) ch = dma_claim_unused_channel(true);
}

}  // namespace

bool Scan::begin(const sign::Layout& layout, const sign::Timing& timing) {
  if (!loaded_) {
    // Pins to a safe state before the machines own them: OE high (off), LE, CLK and data low.
    uint32_t mask = (0xFu << board::kDataBase) | (1u << board::kClk) | (1u << board::kOe) | (1u << board::kLe);
    if (!pio_can_add_program(kPio, &sign_data_program) || !pio_can_add_program(kPio, &sign_timing_program)) return false;
    off_data_ = pio_add_program(kPio, &sign_data_program);
    off_timing_ = pio_add_program(kPio, &sign_timing_program);
    sm_data_ = pio_claim_unused_sm(kPio, true);
    sm_timing_ = pio_claim_unused_sm(kPio, true);
    pio_sm_set_pins_with_mask(kPio, sm_timing_, 1u << board::kOe, mask);
    pio_sm_set_pindirs_with_mask(kPio, sm_timing_, mask, mask);
    for (int i = 0; i < 4; ++i) pio_gpio_init(kPio, board::kDataBase + i);
    pio_gpio_init(kPio, board::kClk);
    pio_gpio_init(kPio, board::kOe);
    pio_gpio_init(kPio, board::kLe);

    uint32_t sys = clock_get_hz(clk_sys);
    pio_sm_config c = sign_data_program_get_default_config(off_data_);
    sm_config_set_out_pins(&c, board::kDataBase, 4);
    sm_config_set_sideset_pins(&c, board::kClk);
    sm_config_set_out_shift(&c, true, true, 32);  // LSB nibble first, autopull every 32 bits
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_TX);
    sm_config_set_clkdiv(&c, static_cast<float>(sys) / (4.0f * timing.clk_hz));
    pio_sm_init(kPio, sm_data_, off_data_, &c);

    c = sign_timing_program_get_default_config(off_timing_);
    sm_config_set_sideset_pins(&c, board::kOe);  // OE, then LE
    sm_config_set_out_shift(&c, true, true, 32);
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_TX);
    sm_config_set_clkdiv(&c, 1.0f);
    pio_sm_init(kPio, sm_timing_, off_timing_, &c);

    claim(ch_data_);
    claim(ch_data_ctrl_);
    claim(ch_timing_);
    claim(ch_timing_ctrl_);
    loaded_ = true;
  }
  configure(layout, timing);
  return true;
}

void Scan::configure(const sign::Layout& layout, const sign::Timing& timing) {
  stop();
  layout_ = layout;
  timing_ = timing;
  timing_.sys_hz = clock_get_hz(clk_sys);
  words_ = sign::data_words(layout_);
  for (auto& b : buf_) b.assign(words_, 0);
  blank_.assign(words_, 0);
  sign::pack_blank(layout_, blank_.data());
  sign::pack_blank(layout_, buf_[0].data());
  sign::pack_blank(layout_, buf_[1].data());
  timing_buf_.assign(sign::timing_words(layout_), 0);
  sign::pack_timing(layout_, timing_, timing_buf_.data());
  g_timing_ptr = timing_buf_.data();
  g_data_ptr = blank_.data();
  back_ = 0;

  // Data: buffer -> data machine's FIFO, then chain to its control channel.
  dma_channel_config c = dma_channel_get_default_config(ch_data_);
  channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
  channel_config_set_read_increment(&c, true);
  channel_config_set_write_increment(&c, false);
  channel_config_set_dreq(&c, pio_get_dreq(kPio, sm_data_, true));
  channel_config_set_chain_to(&c, ch_data_ctrl_);
  dma_channel_configure(ch_data_, &c, &kPio->txf[sm_data_], blank_.data(), words_, false);
  // Control: the pointer -> the data channel's read address, which starts it.
  c = dma_channel_get_default_config(ch_data_ctrl_);
  channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
  channel_config_set_read_increment(&c, false);
  channel_config_set_write_increment(&c, false);
  dma_channel_configure(ch_data_ctrl_, &c, &dma_hw->ch[ch_data_].al3_read_addr_trig, &g_data_ptr, 1, false);

  c = dma_channel_get_default_config(ch_timing_);
  channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
  channel_config_set_read_increment(&c, true);
  channel_config_set_write_increment(&c, false);
  channel_config_set_dreq(&c, pio_get_dreq(kPio, sm_timing_, true));
  channel_config_set_chain_to(&c, ch_timing_ctrl_);
  dma_channel_configure(ch_timing_, &c, &kPio->txf[sm_timing_], timing_buf_.data(), timing_buf_.size(), false);
  c = dma_channel_get_default_config(ch_timing_ctrl_);
  channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
  channel_config_set_read_increment(&c, false);
  channel_config_set_write_increment(&c, false);
  dma_channel_configure(ch_timing_ctrl_, &c, &dma_hw->ch[ch_timing_].al3_read_addr_trig, &g_timing_ptr, 1, false);

  start();
}

void Scan::stop() {
  if (!loaded_) return;
  // Unchain before aborting, so an abort can't set off the control channel.
  for (int ch : {ch_data_, ch_timing_}) {
    dma_channel_config c = dma_get_channel_config(ch);
    channel_config_set_chain_to(&c, ch);
    dma_channel_set_config(ch, &c, false);
  }
  dma_channel_abort(ch_data_ctrl_);
  dma_channel_abort(ch_timing_ctrl_);
  dma_channel_abort(ch_data_);
  dma_channel_abort(ch_timing_);
  pio_set_sm_mask_enabled(kPio, (1u << sm_data_) | (1u << sm_timing_), false);
  // OE high, LE low; CLK low.
  pio_sm_exec(kPio, sm_timing_, pio_encode_nop() | pio_encode_sideset(2, 0b01));
  pio_sm_exec(kPio, sm_data_, pio_encode_nop() | pio_encode_sideset(1, 0));
  running_ = false;
}

void Scan::start() {
  if (!loaded_) return;
  stop();
  for (int sm : {sm_data_, sm_timing_}) {
    pio_sm_clear_fifos(kPio, sm);
    pio_sm_restart(kPio, sm);
  }
  pio_sm_exec(kPio, sm_data_, pio_encode_jmp(off_data_) | pio_encode_sideset(1, 0));
  pio_sm_exec(kPio, sm_timing_, pio_encode_jmp(off_timing_) | pio_encode_sideset(2, 0b01));
  // IRQ 0 clear; IRQ 1 set, so the data machine shifts the first plane without waiting for a latch.
  kPio->irq = 0b11;
  kPio->irq_force = 0b10;
  // Re-chain and start both streams from the top.
  dma_channel_config c = dma_get_channel_config(ch_data_);
  channel_config_set_chain_to(&c, ch_data_ctrl_);
  dma_channel_set_config(ch_data_, &c, false);
  c = dma_get_channel_config(ch_timing_);
  channel_config_set_chain_to(&c, ch_timing_ctrl_);
  dma_channel_set_config(ch_timing_, &c, false);
  dma_channel_set_trans_count(ch_data_, words_, false);
  dma_channel_set_trans_count(ch_timing_, timing_buf_.size(), false);
  dma_start_channel_mask((1u << ch_data_ctrl_) | (1u << ch_timing_ctrl_));
  pio_enable_sm_mask_in_sync(kPio, (1u << sm_data_) | (1u << sm_timing_));
  running_ = true;
}

bool Scan::reading(const uint32_t* buf) const {
  if (!running_) return false;
  uintptr_t a = dma_hw->ch[ch_data_].read_addr;
  uintptr_t lo = reinterpret_cast<uintptr_t>(buf);
  return a >= lo && a <= lo + words_ * sizeof(uint32_t);
}

uint32_t* Scan::back() {
  uint32_t* b = buf_[back_].data();
  // The DMA may still be on its last pass of this buffer from before the previous present().
  while (g_data_ptr != b && reading(b)) tight_loop_contents();
  return b;
}

void Scan::present() {
  g_data_ptr = buf_[back_].data();
  back_ ^= 1;
}

void Scan::show_blank() { g_data_ptr = blank_.data(); }

}  // namespace hw
