#include <doctest.h>

#include <set>
#include <vector>

#include "sign/frame.h"
#include "sign/module.h"

using namespace sign;

namespace {
Layout one_module() {
  Layout l;
  l.modules = {{0, 0}};
  return l;
}
// The lane bit of clock k in a plane block (after its count word).
bool bit_at(const uint32_t* block, int k, int lane) { return (block[1 + k / 8] >> (4 * (k % 8) + lane)) & 1; }
}  // namespace

TEST_CASE("the board's column wiring") {
  // U201/U202 carry 16 columns: the left 8 on OUT8-15, the right 8 on OUT7-0.
  CHECK(col_to_out(1, 16) == 8);
  CHECK(col_to_out(8, 16) == 15);
  CHECK(col_to_out(9, 16) == 7);
  CHECK(col_to_out(16, 16) == 0);
  // The 5x7's U203 carries 13: OUT13-15 unused.
  CHECK(col_to_out(1, 13) == 8);
  CHECK(col_to_out(5, 13) == 12);
  CHECK(col_to_out(6, 13) == 7);
  CHECK(col_to_out(13, 13) == 0);
}

TEST_CASE("a 5x7 module's 56 bits, in shift order") {
  BitSource b[kBitsPerModule];
  module_bits(k5x7, b);
  CHECK(b[0].column == -1);   // U203 OUT15: not connected
  CHECK(b[2].column == -1);   // U203 OUT13
  CHECK(b[3].column == 36);   // U203 OUT12 = its 5th column = column 37 of 45
  CHECK(b[32].column == 7);   // U201 OUT15 = column 8
  CHECK(b[47].column == 15);  // U201 OUT0 = column 16
  CHECK(b[48].row == 7);      // QH first
  CHECK(b[55].row == 0);      // QA = ROW1 last
  std::set<int> cols;
  for (const BitSource& s : b) {
    if (s.column >= 0) cols.insert(s.column);
  }
  CHECK(cols.size() == 45);
  CHECK(*cols.begin() == 0);
  CHECK(*cols.rbegin() == 44);
}

TEST_CASE("a 6x8 module uses all 48 outputs") {
  BitSource b[kBitsPerModule];
  module_bits(k6x8, b);
  std::set<int> cols;
  for (const BitSource& s : b) {
    if (s.column >= 0) cols.insert(s.column);
  }
  CHECK(cols.size() == 48);
}

TEST_CASE("packing: count word, row select and a column bit") {
  Layout l = one_module();
  std::vector<uint8_t> duty(7 * 45, 0);
  duty[0 * 45 + 7] = 1;  // row 1, column 8: plane 0 only
  std::vector<uint32_t> out(data_words(l));
  CHECK(out.size() == 7 * 8 * 8);
  pack_frame(l, {duty.data()}, out.data());
  const uint32_t* first = out.data();  // row 0, plane 0
  CHECK(first[0] == 55);
  // Port 0 is DATA0 on GPIO5: lane bit 3. Rows QH..QB off (1), QA on (0).
  CHECK(first[1 + 6] == 0x08888888u);
  CHECK(bit_at(first, 32, 3));       // U201 OUT15 = column 8
  CHECK_FALSE(bit_at(first, 33, 3));
  const uint32_t* second = first + 8;  // row 0, plane 2: the pixel's duty has no bit 2
  CHECK_FALSE(bit_at(second, 32, 3));
  const uint32_t* row1 = first + 8 * 8;  // row 1, plane 0: QB on
  CHECK(bit_at(row1, 55, 3));
  CHECK_FALSE(bit_at(row1, 54, 3));
  CHECK_FALSE(bit_at(row1, 32, 3));
}

TEST_CASE("the blank frame has every row off") {
  Layout l = one_module();
  std::vector<uint32_t> out(data_words(l));
  pack_blank(l, out.data());
  for (int r = 0; r < 7; ++r) CHECK(out[r * 64 + 1 + 6] == 0x88888888u);
  CHECK(out[1] == 0);
}

TEST_CASE("two ports: each on its own lane") {
  Layout l;
  l.modules = {{0, 0}, {1, 0}};
  std::vector<uint8_t> d0(7 * 45, 0), d1(7 * 45, 0);
  d1[7] = 1;
  std::vector<uint32_t> out(data_words(l));
  pack_frame(l, {d0.data(), d1.data()}, out.data());
  CHECK_FALSE(bit_at(out.data(), 32, 3));
  CHECK(bit_at(out.data(), 32, 2));  // DATA1 on GPIO4: lane bit 2
}

TEST_CASE("chains: the farthest module first, shorter chains padded at the front") {
  Layout l;
  l.modules = {{0, 0}, {0, 1}, {1, 0}};  // two on port 0, one on port 1
  CHECK(l.clocks() == 112);
  std::vector<uint8_t> near(7 * 45, 0), far(7 * 45, 0), other(7 * 45, 0);
  far[7] = 1;
  other[7] = 1;
  std::vector<uint32_t> out(data_words(l));
  pack_frame(l, {near.data(), far.data(), other.data()}, out.data());
  CHECK(out[0] == 111);
  CHECK(bit_at(out.data(), 32, 3));        // port 0: the far module's column 8 comes first
  CHECK_FALSE(bit_at(out.data(), 56 + 32, 3));
  CHECK_FALSE(bit_at(out.data(), 32, 2));  // port 1: padding first
  CHECK(bit_at(out.data(), 56 + 32, 2));
}

TEST_CASE("mirroring for bring-up") {
  Layout l = one_module();
  l.mirror_x = true;
  std::vector<uint8_t> duty(7 * 45, 0);
  duty[44 - 7] = 1;  // shows at column 8 when mirrored
  std::vector<uint32_t> out(data_words(l));
  pack_frame(l, {duty.data()}, out.data());
  CHECK(bit_at(out.data(), 32, 3));
}

TEST_CASE("timing words: long blanks at the row change, binary-weighted on-times") {
  Layout l = one_module();
  Timing t;  // 150 MHz, LSB 1 us
  std::vector<uint32_t> w(timing_words(l));
  pack_timing(l, t, w.data());
  CHECK(w[0] == 374);  // 2.5 us before the row-changing LE, minus the loop's extra cycle
  CHECK(w[1] == 524);  // 3.5 us after it
  CHECK(w[2] == 148);  // plane 0: 1 us
  CHECK(w[3] == 9);    // plane 2, same row: 10 cycles before LE
  CHECK(w[4] == 0);
  CHECK(w[5] == 598);  // plane 2: 4 us
  CHECK(w[23] == 298); // plane 1 last: 2 us
  t.lsb_ns = 50;       // below the TM5020A's 100 ns: held at 100 ns
  pack_timing(l, t, w.data());
  CHECK(w[2] == 13);
}

TEST_CASE("refresh estimate") {
  Layout l = one_module();
  Timing t;
  double us = frame_us(l, t);
  CHECK(us > 1800);
  CHECK(us < 2000);  // about 530 Hz at a 1 us LSB
  t.lsb_ns = 100;
  CHECK(1e6 / frame_us(l, t) > 2500);  // about 2.6 kHz at 100 ns, bound by the 4.5 us shift
}
