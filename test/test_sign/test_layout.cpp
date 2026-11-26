// Layouts of more than one line: the console's layout syntax, the geometry and tiling marquee draws on, and the
// duties each module reads through the tiling.

#include <doctest.h>

#include <vector>

#include <marquee.h>

#include "sign/commands.h"
#include "sign/duty.h"

using namespace sign;

namespace {
int lit(const std::vector<uint8_t>& d) {
  int n = 0;
  for (uint8_t v : d) n += v > 0;
  return n;
}
}  // namespace

TEST_CASE("layout: lines, upside-down modules and chain places from the console") {
  Layout l;
  REQUIRE(parse_layout("0 / 1r", l));
  REQUIRE(l.modules.size() == 2);
  CHECK(l.modules[0].port == 0);
  CHECK(l.modules[0].line == 0);
  CHECK_FALSE(l.modules[0].rot180);
  CHECK(l.modules[1].port == 1);
  CHECK(l.modules[1].col == 0);
  CHECK(l.modules[1].line == 1);
  CHECK(l.modules[1].rot180);
  CHECK(l.lines() == 2);
  CHECK(l.cells_across() == 9);
  CHECK(geometry(l) == marquee::Geometry{5, 7, 1, 5, 9, 2});  // butted 5x7 boards

  // Two lines of two: the lower modules chained from the upper ones.
  REQUIRE(parse_layout("0 1 / 0 1", l));
  REQUIRE(l.modules.size() == 4);
  CHECK(l.modules[2].port == 0);
  CHECK(l.modules[2].chain_pos == 1);
  CHECK(l.modules[2].col == 0);
  CHECK(l.modules[2].line == 1);
  CHECK(l.modules[3].port == 1);
  CHECK(l.modules[3].chain_pos == 1);
  CHECK(l.modules[3].col == 9);
  CHECK(l.max_chain() == 2);
  CHECK(geometry(l).cols == 18);

  REQUIRE(parse_layout("0.1 0", l));  // the far module on the left
  CHECK(l.modules[0].chain_pos == 1);
  CHECK(l.modules[1].chain_pos == 0);
  CHECK(l.modules[1].col == 9);

  REQUIRE(parse_layout("0 1 / 0", l));  // a short line: nothing shows in the cells it doesn't cover
  CHECK(l.cells_across() == 18);
  CHECK(tiling(l).valid());

  // The gap and the mirror stay as they were.
  l.gap_y = 9;
  l.mirror_x = true;
  REQUIRE(parse_layout("0", l));
  CHECK(l.gap_y == 9);
  CHECK(l.mirror_x);

  // Anything else is refused, and the layout stays as it was.
  for (const char* bad : {"", "4", "01", "0r1", "0 0.0", "0.8", "0.", "0.0.1", "0 /", "/ 0", "0 // 1", "0 r", "0x",
                          "0 0 0 0 0 0 0 0 0"}) {
    CAPTURE(bad);
    CHECK_FALSE(parse_layout(bad, l));
  }
  CHECK(l.modules.size() == 1);
}

TEST_CASE("status prints the layout as the layout command takes it") {
  struct Case {
    const char* in;
    const char* out;
  };
  const Case cases[] = {{"0 1", "0 1"},         {"0  0", "0 0"},           {"0.0 0.1", "0 0"},
                        {"0.1 0", "0.1 0"},     {"0/1r", "0 / 1r"},        {"0 1 / 0 1", "0 1 / 0 1"},
                        {"1.2r 1", "1.2r 1"}};
  for (const Case& c : cases) {
    CAPTURE(c.in);
    Layout a, b;
    REQUIRE(parse_layout(c.in, a));
    CHECK(format_layout(a) == c.out);
    REQUIRE(parse_layout(format_layout(a), b));
    REQUIRE(b.modules.size() == a.modules.size());
    for (size_t m = 0; m < a.modules.size(); ++m) {
      CHECK(b.modules[m].port == a.modules[m].port);
      CHECK(b.modules[m].chain_pos == a.modules[m].chain_pos);
      CHECK(b.modules[m].col == a.modules[m].col);
      CHECK(b.modules[m].line == a.modules[m].line);
      CHECK(b.modules[m].rot180 == a.modules[m].rot180);
    }
  }
  CHECK(format_layout(layout_from_presence(0b11, 2, k5x7)) == "0 1");
}

TEST_CASE("a stacked module shows the line below; an upside-down one shows it turned") {
  Layout l;
  REQUIRE(parse_layout("0 / 1", l));
  marquee::Canvas c(geometry(l));
  REQUIRE(c.height() == 19);                  // 7 rows, 5 of gap, 7 rows
  c.set(0, 0, marquee::colors::white);        // the top line's top-left
  c.set(0, 8, marquee::colors::white);        // a gap row: no LED shows it
  c.set(0, 12, marquee::Rgb(160, 0, 0));      // the lower line's top-left
  c.set(6, 12, marquee::Rgb(64, 0, 0));       // ...its second cell
  c.set(52, 18, marquee::Rgb(24, 0, 0));      // ...and its bottom-right
  marquee::LevelMap levels;
  std::vector<uint8_t> top(7 * 45), bottom(7 * 45);
  module_duty(c, tiling(l), 0, levels, top.data());
  module_duty(c, tiling(l), 1, levels, bottom.data());
  CHECK(top[0] == 255);
  CHECK(lit(top) == 1);
  CHECK(bottom[0] == 91);
  CHECK(bottom[5] == 12);
  CHECK(bottom[6 * 45 + 44] == 1);
  CHECK(lit(bottom) == 3);

  // Upside down, the module's own first LED is the display's bottom-right.
  REQUIRE(parse_layout("0 / 1r", l));
  module_duty(c, tiling(l), 1, levels, bottom.data());
  CHECK(bottom[0] == 1);
  CHECK(bottom[6 * 45 + 44] == 91);
  CHECK(bottom[6 * 45 + 39] == 12);

  // With no gap the lower line starts on the row after the top one.
  l.gap_y = 0;
  CHECK(geometry(l).height() == 14);
  CHECK(tiling(l).pixel(1, 44, 6).y == 7);
}

TEST_CASE("the player takes the layout's tiling, so test-tiles walks the modules in order") {
  Layout l;
  REQUIRE(parse_layout("0 1 / 0 1r", l));
  marquee::Geometry g = geometry(l);
  marquee::Player p(g);
  REQUIRE(p.set_tiling(tiling(l)));
  CHECK(p.tiling().size() == 4);
  marquee::Canvas c(g);
  marquee::LevelMap levels;
  std::vector<std::vector<uint8_t>> d(4, std::vector<uint8_t>(7 * 45));
  p.play("{anim:test-tiles}", 0);
  p.update(4600, c);  // the fourth module's turn: the upside-down one
  for (int m = 0; m < 4; ++m) module_duty(c, p.tiling(), m, levels, d[m].data());
  CHECK(lit(d[0]) == 0);
  CHECK(lit(d[2]) == 0);
  CHECK(lit(d[3]) > 0);

  // Two modules in one place: no tiling, and main.cpp says so.
  Layout bad = l;
  bad.modules[1].col = 0;
  CHECK_FALSE(tiling(bad).valid());
  CHECK_FALSE(p.set_tiling(tiling(bad)));
}
