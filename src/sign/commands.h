#pragma once
// Parsing for the USB serial commands (the handling is in main.cpp).

#include <string>
#include <string_view>

#include "sign/frame.h"

namespace sign {

// "verb rest of line" -> verb, rest (both trimmed).
void split_command(std::string_view line, std::string& verb, std::string& rest);

// The modules in reading order, left to right, with '/' between lines. Each is its port, then optionally '.' and
// its chain position, then 'r' if it is mounted upside down. Without a position a module takes the nearest free
// place on its port's chain, so the first listed is nearest the controller.
//   "0 1"        port 0 on the left, port 1 on the right
//   "0 0"        two chained on port 0
//   "0 / 1r"     port 0 on top; port 1 below, upside down
//   "0 1 / 0 1"  two lines of two, the lower ones chained from the upper ones
//   "0.1 0"      two chained on port 0, the far one on the left
// The type, gap_y and mirror are kept from out. Returns false, leaving out unchanged, on anything else.
bool parse_layout(std::string_view args, Layout& out);

// The layout in the form parse_layout takes, with chain positions only where they aren't the implied ones.
std::string format_layout(const Layout& l);

// Layout from a presence mask: one module on each present port, side by side in port order. None present:
// ports 0 and 1.
Layout layout_from_presence(uint8_t mask, int ports_on_board, const ModuleType& type);

}  // namespace sign
