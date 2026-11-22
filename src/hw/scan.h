#pragma once
// The scan: two PIO state machines fed by four DMA channels, looping over a frame without the CPU.
//
// Each stream has a data channel and a control channel. When the data channel finishes a pass it chains to
// the control channel, which reloads it from a pointer in RAM and starts it again. Changing the pointer
// (present()) shows a new frame from the next pass. The timing stream doesn't change with the picture.

#include <cstddef>
#include <cstdint>
#include <vector>

#include "sign/frame.h"

namespace hw {

class Scan {
 public:
  // Loads the programs, sets the pins (OE high first) and starts scanning the blank frame.
  bool begin(const sign::Layout& layout, const sign::Timing& timing);
  // New layout or timing: stops, rebuilds the buffers and starts again on the blank frame.
  void configure(const sign::Layout& layout, const sign::Timing& timing);

  // Halts both machines and the DMA with OE high, LE and CLK low. Safe to call twice.
  void stop();
  // Starts from the first plane of the shown buffer: a full shift and latch before OE first goes low.
  void start();
  bool running() const { return running_; }

  // The buffer to fill next; waits (at most a frame) until the DMA has left it.
  uint32_t* back();
  // Shows the back buffer from the next pass.
  void present();
  // Shows the blank frame from the next pass (or at start()).
  void show_blank();

  size_t data_words() const { return words_; }
  const sign::Layout& layout() const { return layout_; }
  const sign::Timing& timing() const { return timing_; }

 private:
  bool reading(const uint32_t* buf) const;

  sign::Layout layout_;
  sign::Timing timing_;
  std::vector<uint32_t> buf_[2], blank_, timing_buf_;
  size_t words_ = 0;
  int back_ = 0;
  bool running_ = false, loaded_ = false;
  int sm_data_ = -1, sm_timing_ = -1;
  unsigned off_data_ = 0, off_timing_ = 0;
  int ch_data_ = -1, ch_data_ctrl_ = -1, ch_timing_ = -1, ch_timing_ctrl_ = -1;
};

}  // namespace hw
