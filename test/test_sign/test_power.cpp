#include <doctest.h>

#include <cmath>
#include <string>
#include <vector>

#include "sign/commands.h"
#include "sign/duty.h"
#include "sign/power.h"

using namespace sign;

TEST_CASE("ports wait for a presence reading and a settled bus") {
  PortPower p;
  p.bus(2.4f, 0);
  CHECK_FALSE(p.want_on());
  p.presence(0b01, 10);
  p.bus(2.4f, 150);
  CHECK_FALSE(p.want_on());  // 200 ms settle
  p.bus(2.4f, 200);
  CHECK(p.want_on());
  CHECK(p.live() == 0b01);
}

TEST_CASE("USB power alone never turns the ports on") {
  PortPower p;
  p.presence(0b11, 0);
  for (uint32_t t = 0; t < 5000; t += 100) p.bus(0.3f, t);  // bus unpowered
  CHECK_FALSE(p.want_on());
}

TEST_CASE("a sag turns the ports off, with hysteresis") {
  PortPower p;
  p.presence(0b01, 0);
  p.bus(2.4f, 0);
  p.bus(2.4f, 300);
  REQUIRE(p.want_on());
  p.bus(2.22f, 310);  // between the thresholds: stays on
  CHECK(p.want_on());
  p.bus(2.19f, 320);
  CHECK_FALSE(p.want_on());
  CHECK(p.bus_drops() == 1);
  p.bus(2.4f, 330);
  CHECK_FALSE(p.want_on());  // settles again first
  p.bus(2.4f, 600);
  CHECK(p.want_on());
}

TEST_CASE("a live port that goes dark is a fault until it comes back") {
  PortPower p;
  p.presence(0b11, 0);
  p.bus(2.4f, 0);
  p.bus(2.4f, 300);
  REQUIRE(p.want_on());
  p.presence(0b01, 1300);  // port 1 lost power (a tripped PTC)
  CHECK(p.state() == PortPower::State::fault);
  CHECK(p.lost() == 0b10);
  CHECK_FALSE(p.want_on());
  p.presence(0b11, 2300);
  CHECK(p.state() == PortPower::State::waiting);
  p.bus(2.4f, 2400);
  p.bus(2.4f, 2700);
  CHECK(p.want_on());
}

TEST_CASE("an absent port at power-up is not a fault") {
  PortPower p;
  p.presence(0b01, 0);
  p.bus(2.4f, 0);
  p.bus(2.4f, 300);
  p.presence(0b01, 1300);
  CHECK(p.want_on());
}

TEST_CASE("governor: ramp, sag and the per-port cap") {
  Governor g;
  CHECK(g.update(0, false, 2.4f, 0.5f) == 0.0f);
  CHECK(g.update(100, true, 2.4f, 0.5f) == doctest::Approx(0.0f));
  CHECK(g.update(600, true, 2.4f, 0.5f) == doctest::Approx(0.5f));
  CHECK(g.update(1200, true, 2.4f, 0.5f) == doctest::Approx(1.0f));
  CHECK(g.update(1300, true, 2.4f, 2.2f) == doctest::Approx(0.5f));  // 1.1 A cap of 2.2 A
  float f = g.update(1400, true, 2.25f, 0.5f);                      // sagging bus
  CHECK(f < 1.0f);
}

TEST_CASE("the governor's sag response follows time, not the picture rate") {
  // Ports on from 0 (the ramp is done by 1 s); the bus sags for 200 ms from 2 s, then comes back.
  auto factor_at = [](uint32_t step, uint32_t until) {
    Governor g;
    float f = 0;
    for (uint32_t t = 0; t <= until; t += step) f = g.update(t, true, t >= 2000 && t < 2200 ? 2.25f : 2.4f, 0.1f);
    return f;
  };
  // One picture per 16 ms gives the first firmware's rule: 10% off per picture while it sags, 0.01 back after.
  CHECK(factor_at(16, 2032) == doctest::Approx(0.9f * 0.9f * 0.9f));
  CHECK(factor_at(16, 2192) == doctest::Approx(std::pow(0.9f, 13.0f)));
  CHECK(factor_at(16, 2496) == doctest::Approx(std::pow(0.9f, 13.0f) + 0.19f));
  // One per 4 ms follows the same curve, within one 16 ms step.
  for (uint32_t until : {2032u, 2192u, 2496u, 2992u}) {
    CAPTURE(until);
    CHECK(factor_at(4, until) == doctest::Approx(factor_at(16, until)).epsilon(0.1));
  }
  CHECK(factor_at(4, 3392) == doctest::Approx(1.0f));
}

TEST_CASE("current estimate") {
  std::vector<uint8_t> full(7 * 45, 255);
  CHECK(module_amps(full.data(), k5x7) == doctest::Approx(0.54f));
  std::vector<uint8_t> none(7 * 45, 0);
  CHECK(module_amps(none.data(), k5x7) == doctest::Approx(0.0f));
  Layout l;
  l.modules = {{0, 0}, {0, 1}, {1, 0}};
  CHECK(worst_port_amps(l, {0.54f, 0.54f, 0.3f}) == doctest::Approx(1.08f));
  std::vector<uint8_t> d = {200, 100};
  scale_duty(d.data(), 2, 0.5f);
  CHECK(d[0] == 100);
  CHECK(d[1] == 50);
}

TEST_CASE("canvas to duty: gap columns skipped, marquee's level map applied") {
  Layout l = layout_from_presence(0b11, 2, k5x7);
  marquee::Geometry g = geometry(l);
  CHECK(g.cols == 18);
  CHECK(g.rows == 1);
  const marquee::Tiling t = tiling(l);
  marquee::Canvas c(g);
  c.set(6, 0, marquee::Rgb(255, 255, 255));   // cell 1, first column: LED column 5
  c.set(54, 2, marquee::Rgb(160, 0, 0));      // second module, cell 0, row 3
  marquee::LevelMap levels;  // gamma 2.2, full brightness, floor 1
  std::vector<uint8_t> d(7 * 45);
  module_duty(c, t, 0, levels, d.data());
  CHECK(d[5] == 255);
  CHECK(d[4] == 0);
  module_duty(c, t, 1, levels, d.data());
  CHECK(d[2 * 45 + 0] == 91);  // normal (160) through gamma 2.2
  // The same levels at the firmware's starting brightness: still four steps, faint held at the floor.
  levels.set_brightness(128);
  c.set(54, 2, marquee::Rgb(24, 0, 0));
  module_duty(c, t, 1, levels, d.data());
  CHECK(d[2 * 45 + 0] == 1);
  module_duty(c, t, 0, levels, d.data());
  CHECK(d[5] == 56);
}

TEST_CASE("commands") {
  std::string verb, rest;
  split_command("  msg  Hello {b}there{/b} ", verb, rest);
  CHECK(verb == "msg");
  CHECK(rest == "Hello {b}there{/b}");
  Layout l;
  REQUIRE(parse_layout("0 1", l));
  CHECK(l.modules.size() == 2);
  CHECK(l.modules[1].port == 1);
  REQUIRE(parse_layout("0 0", l));
  CHECK(l.modules[1].chain_pos == 1);
  CHECK_FALSE(parse_layout("5", l));
  CHECK_FALSE(parse_layout("01", l));
  CHECK_FALSE(parse_layout("", l));
  Layout p = layout_from_presence(0b10, 2, k5x7);
  CHECK(p.modules.size() == 1);
  CHECK(p.modules[0].port == 1);
  CHECK(layout_from_presence(0, 2, k5x7).modules.size() == 2);
}
