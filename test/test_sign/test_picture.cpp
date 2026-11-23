#include <doctest.h>

#include <cmath>
#include <string>
#include <vector>

#include <marquee.h>

#include "sign/duty.h"

using namespace sign;

namespace {
// Time between picture changes while two modules scroll a message, making a picture every kPictureMs.
std::vector<uint32_t> step_gaps(int cps) {
  marquee::Geometry g{5, 7, 1, 0, 18, 1};
  marquee::Player p(g);
  p.set_monochrome(true);
  p.play("{mode:scroll}{speed:" + std::to_string(cps) + "}" + std::string(40, 'I'), 0);
  marquee::Canvas c(g), prev(g);
  std::vector<uint32_t> gaps;
  uint32_t last = 0;
  for (uint32_t now = kPictureMs; now < 3000; now += kPictureMs) {
    p.update(now, c);
    if (!(c == prev)) {
      if (last) gaps.push_back(now - last);
      last = now;
      prev = c;
    }
  }
  return gaps;
}
}  // namespace

TEST_CASE("a scroll steps evenly at the picture rate") {
  for (int cps : {3, 5, 7, 10}) {
    CAPTURE(cps);
    double ideal = 1000.0 / (cps * 6);  // ms per step: a virtual pixel at a time, 6 to a character
    std::vector<uint32_t> gaps = step_gaps(cps);
    REQUIRE(gaps.size() > 20);
    for (uint32_t gap : gaps) CHECK(std::abs(gap - ideal) <= ideal / 4);
  }
}
