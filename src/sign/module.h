#pragma once
// The LED modules and how their 56-bit shift chain is wired (board repo: DESIGN.md §0b, scripts/char_variants.py).
//
// Each module: DATA in -> 74AHC595 (row select) -> U201 -> U202 -> U203 (TM5020A column drivers) -> DATA out.
// So of the 56 bits shifted into a module, the first 16 end up in U203 (first bit -> OUT15), the next 16 in
// U202, then U201, and the last 8 in the '595 (first of them -> QH, last -> QA). QA..QG (QH on the 6x8) drive
// the row FETs, low = row on. In a chain, the farthest module's bits go first.

#include <cstdint>

namespace sign {

struct ModuleType {
  const char* name;
  uint8_t cells;   // characters across
  uint8_t cell_w;  // LED columns per character
  uint8_t cell_h;  // LED rows
  constexpr int columns() const { return cells * cell_w; }
  constexpr int rows() const { return cell_h; }
};

constexpr ModuleType k5x7{"5x7", 9, 5, 7};  // 315 LEDs, 45 columns: U203 OUT13-15 unused
constexpr ModuleType k6x8{"6x8", 8, 6, 8};  // 384 LEDs, 48 columns, QH = ROW8

constexpr int kBitsPerModule = 56;
constexpr int kDrivers = 3;

// The TM5020A output for column j (1-based) of the n columns a driver carries: the board's col_to_out() from
// scripts/char_variants.py. Driver i (U201..U203) carries columns 16i+1..16i+16, left to right on the board.
constexpr int col_to_out(int j, int n) {
  int right = n < 8 ? n : 8;
  return j > n - right ? n - j : 8 + (j - 1);
}

// What one of the 56 bits shifted into a module drives.
struct BitSource {
  int8_t column;  // >= 0: this LED column (0-based, left to right) of the current row
  int8_t row;     // >= 0: the '595 output for this row (0 = QA = ROW1); 0 = on, so 1 unless it's the row shown
};

// The 56 bit sources of a module, in shift order (index 0 is shifted first).
void module_bits(const ModuleType& t, BitSource out[kBitsPerModule]);

}  // namespace sign
