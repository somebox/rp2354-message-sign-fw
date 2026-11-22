#pragma once
// Parsing for the USB serial commands (the handling is in main.cpp).

#include <string>
#include <string_view>

#include "sign/frame.h"

namespace sign {

// "verb rest of line" -> verb, rest (both trimmed).
void split_command(std::string_view line, std::string& verb, std::string& rest);

// "0 1" = one module on port 0, then one on port 1, left to right; "0 0" = two chained on port 0 (the first
// listed nearest the controller). Returns false on anything else.
bool parse_layout(std::string_view args, Layout& out);

// Layout from a presence mask: one module on each present port, in port order. None present: ports 0 and 1.
Layout layout_from_presence(uint8_t mask, int ports_on_board, const ModuleType& type);

}  // namespace sign
