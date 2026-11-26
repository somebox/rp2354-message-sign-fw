#pragma once
// Frame packing: LED duties -> the word streams the two PIO state machines read through DMA.
//
// Scan order (DESIGN D1/D3): row by row, all eight bit-planes of a row, then the next row. Planes go
// 0, 2, 3, 4, 5, 6, 7, 1: the shortest right after the row change and a short one last in the row.
//
// Data stream, per row and plane: one word with (clocks - 1), then the bits, 8 clocks per word, 4 bits per clock
// (one per port lane), lowest nibble first. The data machine shifts them out with `out pins, 4` from GPIO2.
//
// Timing stream, per row and plane: three words, the cycle counts for the timing machine: blank before the
// latch, blank after it, and OE low. A row change gets the long blanks (>= 2 us before LE, >= 3 us after).

#include <cstddef>
#include <cstdint>
#include <vector>

#include "sign/module.h"

namespace sign {

constexpr int kPlanes = 8;
constexpr uint8_t kPlaneOrder[kPlanes] = {0, 2, 3, 4, 5, 6, 7, 1};

// The lane (bit of the `out pins, 4` nibble from GPIO2) that carries each port's DATA:
// DATA0 on GPIO5, DATA1 on GPIO4, DATA2 on GPIO2, DATA3 on GPIO3.
constexpr uint8_t kLaneOfPort[4] = {3, 2, 0, 1};
constexpr int kPorts = 4;

constexpr int kMaxChain = 8;  // modules on one port

// A module: where it is wired, and where it sits on the display.
struct Placement {
  uint8_t port;          // 0-3
  uint8_t chain_pos;     // 0 = the module nearest the controller on that port
  uint16_t col = 0;      // its first cell on the display, counted across
  uint8_t line = 0;      // its line, counted down
  bool rot180 = false;   // mounted upside down: its own top-left LED is at the display's bottom-right
};

// The modules that make up the display, in reading order (marquee's tiling numbers them the same way).
// Lines of modules make a display of several lines, one marquee geometry with gap_y unlit rows between them.
struct Layout {
  ModuleType type = k5x7;
  std::vector<Placement> modules;
  // Unlit virtual rows between lines. Butted 5x7 boards are 29.74 mm tall at a 2.54 mm LED pitch, 11.7 rows
  // from one line's top row to the next: 7 lit, and 5 for the gap. Spaced lines need more; `test gaps` checks it.
  uint8_t gap_y = 5;
  bool mirror_x = false;  // for bring-up: every module's columns run right to left
  bool mirror_y = false;  // rows run bottom to top

  int chain_len(int port) const;
  int max_chain() const;
  int lines() const;         // lines of modules
  int cells_across() const;  // the longest line, in cells
  int rows() const { return type.rows(); }
  int clocks() const { return max_chain() * kBitsPerModule; }  // shift clocks per plane
};

size_t data_words(const Layout& l);    // rows * planes * (1 + clocks / 8)
size_t timing_words(const Layout& l);  // rows * planes * 3

// duty[m]: module m's PWM duties, rows * columns bytes, row-major, columns left to right.
void pack_frame(const Layout& l, const std::vector<const uint8_t*>& duty, uint32_t* out);
// Every row off and every column off: shown before OE first goes low.
void pack_blank(const Layout& l, uint32_t* out);

struct Timing {
  uint32_t sys_hz = 150000000;   // the timing machine runs at the system clock
  uint32_t lsb_ns = 1000;        // bit-plane 0's OE time; the TM5020A needs >= 100 ns
  uint32_t row_pre_ns = 2500;    // OE high before a row-changing LE (>= 2 us, D1)
  uint32_t row_post_ns = 3500;   // LE to OE low at a row change (>= 3 us, D3)
  uint32_t latch_pre_cycles = 10;  // within a row: LE >= 50 ns after the last CLK
  uint32_t clk_hz = 12500000;    // shift clock, for the refresh estimate
};

void pack_timing(const Layout& l, const Timing& t, uint32_t* out);

// Estimated full-frame scan time in microseconds (each plane waits for its shift if that is longer).
double frame_us(const Layout& l, const Timing& t);

}  // namespace sign
