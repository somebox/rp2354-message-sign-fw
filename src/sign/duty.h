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

// The display marquee draws on: every cell across the longest line, every line down; one unlit column between
// characters and the layout's gap_y rows between lines.
marquee::Geometry geometry(const Layout& l);

// marquee's tiling of that display: tile m is module m, at its cell and turned if it is upside down. The player
// takes it for test-tiles; module_duty reads the canvas through it.
marquee::Tiling tiling(const Layout& l);

// Module m's duties (rows * columns, row-major, in the module's own order: column 0 is its left end the right way
// up) from the canvas, read through the tiling. marquee's LevelMap turns its perceptual levels into duties: the
// user brightness, then gamma, then the floor, the same as a FastLED display would use.
void module_duty(const marquee::Canvas& c, const marquee::Tiling& t, int m, const marquee::LevelMap& levels,
                 uint8_t* out);

// Average supply current of one module at these duties. One 5x7 at full white draws about 0.54 A from the
// 5 V bus (DESIGN §0, 0.66 A on VLED): 12 mA for each lit column, as one row is lit at a time.
constexpr float kAmpsPerColumn = 0.54f / 45;
float module_amps(const uint8_t* duty, const ModuleType& t);

// Highest per-port current for the frame, from each module's current.
float worst_port_amps(const Layout& l, const std::vector<float>& module_amps);

// Scales duties by factor (0..1), in place.
void scale_duty(uint8_t* duty, int n, float factor);

}  // namespace sign
