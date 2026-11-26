#include "sign/duty.h"

#include <algorithm>
#include <utility>

namespace sign {

marquee::Geometry geometry(const Layout& l) {
  marquee::Geometry g;
  g.cell_w = l.type.cell_w;
  g.cell_h = l.type.cell_h;
  g.gap_x = 1;
  g.gap_y = l.gap_y;
  g.cols = static_cast<uint16_t>(l.cells_across());
  g.rows = static_cast<uint16_t>(l.lines());
  return g;
}

marquee::Tiling tiling(const Layout& l) {
  std::vector<marquee::Tile> tiles;
  for (const Placement& p : l.modules) {
    marquee::Tile t;
    t.col = p.col;
    t.row = p.line;
    t.cols = l.type.cells;
    t.rows = 1;
    t.rot180 = p.rot180;
    tiles.push_back(t);
  }
  return marquee::Tiling(geometry(l), std::move(tiles));
}

void module_duty(const marquee::Canvas& c, const marquee::Tiling& t, int m, const marquee::LevelMap& levels,
                 uint8_t* out) {
  const int cols = t.led_width(m), rows = t.led_height(m);
  for (int r = 0; r < rows; ++r) {
    for (int col = 0; col < cols; ++col) {
      marquee::Point p = t.pixel(m, col, r);
      out[r * cols + col] = levels.duty(c.get(p.x, p.y).level());
    }
  }
}

float module_amps(const uint8_t* duty, const ModuleType& t) {
  uint32_t sum = 0;
  for (int i = 0; i < t.rows() * t.columns(); ++i) sum += duty[i];
  return kAmpsPerColumn * sum / 255.0f / t.rows();
}

float worst_port_amps(const Layout& l, const std::vector<float>& amps) {
  float port[kPorts] = {0, 0, 0, 0};
  for (size_t m = 0; m < l.modules.size() && m < amps.size(); ++m) port[l.modules[m].port & 3] += amps[m];
  return *std::max_element(port, port + kPorts);
}

void scale_duty(uint8_t* duty, int n, float factor) {
  if (factor >= 1.0f) return;
  uint32_t k = static_cast<uint32_t>(std::max(0.0f, factor) * 256.0f);
  for (int i = 0; i < n; ++i) duty[i] = static_cast<uint8_t>((duty[i] * k) >> 8);
}

}  // namespace sign
