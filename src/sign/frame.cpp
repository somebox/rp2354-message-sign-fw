#include "sign/frame.h"

#include <algorithm>
#include <cstring>

namespace sign {

int Layout::chain_len(int port) const {
  int n = 0;
  for (const Placement& p : modules) {
    if (p.port == port) n = std::max(n, p.chain_pos + 1);
  }
  return n;
}

int Layout::max_chain() const {
  int n = 1;
  for (int p = 0; p < kPorts; ++p) n = std::max(n, chain_len(p));
  return n;
}

int Layout::lines() const {
  int n = 1;
  for (const Placement& p : modules) n = std::max(n, p.line + 1);
  return n;
}

int Layout::cells_across() const {
  int n = type.cells;
  for (const Placement& p : modules) n = std::max(n, p.col + type.cells);
  return n;
}

size_t data_words(const Layout& l) { return static_cast<size_t>(l.rows()) * kPlanes * (1 + l.clocks() / 8); }

size_t timing_words(const Layout& l) { return static_cast<size_t>(l.rows()) * kPlanes * 3; }

namespace {

// For each port, the module (display index) at each chain position, or -1.
void chains(const Layout& l, int out[kPorts][kMaxChain]) {
  for (int p = 0; p < kPorts; ++p) {
    for (int c = 0; c < kMaxChain; ++c) out[p][c] = -1;
  }
  for (size_t m = 0; m < l.modules.size(); ++m) {
    const Placement& pl = l.modules[m];
    if (pl.port < kPorts && pl.chain_pos < kMaxChain) out[pl.port][pl.chain_pos] = static_cast<int>(m);
  }
}

// duty == nullptr: the blank frame, every row off and every column off.
void pack(const Layout& l, const std::vector<const uint8_t*>* duty, uint32_t* out) {
  BitSource src[kBitsPerModule];
  module_bits(l.type, src);
  int chain[kPorts][kMaxChain];
  chains(l, chain);
  const int L = l.max_chain();
  const int clocks = l.clocks();
  const int cols = l.type.columns();
  const int words = clocks / 8;

  for (int r = 0; r < l.rows(); ++r) {
    int row_line = l.mirror_y ? l.rows() - 1 - r : r;  // which '595 output this display row is
    for (int pi = 0; pi < kPlanes; ++pi) {
      int plane = kPlaneOrder[pi];
      *out++ = static_cast<uint32_t>(clocks - 1);
      uint32_t* bits = out;
      std::memset(bits, 0, sizeof(uint32_t) * words);
      for (int p = 0; p < kPorts; ++p) {
        int len = l.chain_len(p);
        if (!len) continue;  // no module: the lane stays low
        uint32_t lane = kLaneOfPort[p];
        // Padding first, so every port's last bit lands on the same clock; then the farthest module first.
        int k = (L - len) * kBitsPerModule;
        for (int c = len - 1; c >= 0; --c) {
          int m = chain[p][c];
          for (int b = 0; b < kBitsPerModule; ++b, ++k) {
            bool on;
            if (src[b].row >= 0) {
              on = !duty || src[b].row != row_line;  // rows are active low
            } else if (duty && src[b].column >= 0 && m >= 0) {
              int col = l.mirror_x ? cols - 1 - src[b].column : src[b].column;
              on = ((*duty)[m][r * cols + col] >> plane) & 1;
            } else {
              on = false;
            }
            if (on) bits[k / 8] |= 1u << (4 * (k % 8) + lane);
          }
        }
      }
      out += words;
    }
  }
}

}  // namespace

void pack_frame(const Layout& l, const std::vector<const uint8_t*>& duty, uint32_t* out) { pack(l, &duty, out); }

void pack_blank(const Layout& l, uint32_t* out) { pack(l, nullptr, out); }

void pack_timing(const Layout& l, const Timing& t, uint32_t* out) {
  auto cycles = [&](uint32_t ns) { return static_cast<uint32_t>((static_cast<uint64_t>(ns) * t.sys_hz + 999999999ull) / 1000000000ull); };
  uint32_t min_on = cycles(100);
  for (int r = 0; r < l.rows(); ++r) {
    for (int pi = 0; pi < kPlanes; ++pi) {
      bool row_change = pi == 0;
      uint32_t pre = row_change ? cycles(t.row_pre_ns) : t.latch_pre_cycles;
      uint32_t post = row_change ? cycles(t.row_post_ns) : 0;
      uint32_t on = std::max(min_on, cycles(t.lsb_ns << kPlaneOrder[pi]));
      // The machine's loops run x + 1 and y + 2 cycles (see hw/scan.cpp).
      *out++ = pre ? pre - 1 : 0;
      *out++ = post ? post - 1 : 0;
      *out++ = on - 2;
    }
  }
}

double frame_us(const Layout& l, const Timing& t) {
  double shift_us = l.clocks() * 1e6 / t.clk_hz + 0.1;  // plus the hand-over between the machines
  double total = 0;
  for (int pi = 0; pi < kPlanes; ++pi) {
    double on = std::max(0.1, t.lsb_ns / 1000.0 * (1u << kPlaneOrder[pi]));
    double blank = pi == 0 ? (t.row_pre_ns + t.row_post_ns) / 1000.0 : 0.1;
    total += std::max(on, shift_us) + blank + 0.25;  // + the LE pulse
  }
  return total * l.rows();
}

}  // namespace sign
