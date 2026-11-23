#pragma once
// From marquee's canvas to LED duties, and the current those duties draw.

#include <cstdint>
#include <vector>

#include <marquee.h>

#include "sign/frame.h"

namespace sign {

// A new picture every 4 ms; the scan shows each one for about two passes. A scroll moves a pixel at a time, so
// its steps can only land on a picture: at 16 ms a 7 cps scroll stepped every 16 or 32 ms, alternating; at 4 ms
// every 20 or 24 ms. main.cpp's `status` shows how long a picture takes to make.
constexpr uint32_t kPictureMs = 4;

// The display marquee draws on: the modules side by side, one unlit column between characters.
marquee::Geometry geometry(const Layout& l);

// Perceptual level (what marquee draws) to PWM duty.
class Gamma {
 public:
  explicit Gamma(float gamma = 2.2f);
  uint8_t operator[](uint8_t level) const { return table_[level]; }

 private:
  uint8_t table_[256];
};

// Module m's duties (rows * columns, row-major) from the canvas, with the user brightness (0-255) applied
// before gamma.
void module_duty(const marquee::Canvas& c, const Layout& l, int m, const Gamma& g, uint8_t brightness, uint8_t* out);

// Average supply current of one module at these duties. One 5x7 at full white draws about 0.54 A from the
// 5 V bus (DESIGN §0, 0.66 A on VLED): 12 mA for each lit column, as one row is lit at a time.
constexpr float kAmpsPerColumn = 0.54f / 45;
float module_amps(const uint8_t* duty, const ModuleType& t);

// Highest per-port current for the frame, from each module's current.
float worst_port_amps(const Layout& l, const std::vector<float>& module_amps);

// Scales duties by factor (0..1), in place.
void scale_duty(uint8_t* duty, int n, float factor);

}  // namespace sign
