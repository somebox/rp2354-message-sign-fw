#include "sign/commands.h"

namespace sign {

namespace {
std::string_view trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) s.remove_suffix(1);
  return s;
}
}  // namespace

void split_command(std::string_view line, std::string& verb, std::string& rest) {
  line = trim(line);
  size_t sp = line.find(' ');
  verb = std::string(line.substr(0, sp));
  rest = sp == std::string_view::npos ? std::string() : std::string(trim(line.substr(sp + 1)));
}

bool parse_layout(std::string_view args, Layout& out) {
  Layout l;
  l.type = out.type;
  l.mirror_x = out.mirror_x;
  l.mirror_y = out.mirror_y;
  int next_pos[kPorts] = {0, 0, 0, 0};
  args = trim(args);
  while (!args.empty()) {
    char c = args.front();
    if (c < '0' || c >= '0' + kPorts) return false;
    int port = c - '0';
    if (next_pos[port] >= 8) return false;
    l.modules.push_back({static_cast<uint8_t>(port), static_cast<uint8_t>(next_pos[port]++)});
    args.remove_prefix(1);
    if (!args.empty() && args.front() != ' ') return false;
    args = trim(args);
  }
  if (l.modules.empty()) return false;
  out = l;
  return true;
}

Layout layout_from_presence(uint8_t mask, int ports_on_board, const ModuleType& type) {
  Layout l;
  l.type = type;
  for (int p = 0; p < ports_on_board; ++p) {
    if (mask & (1u << p)) l.modules.push_back({static_cast<uint8_t>(p), 0});
  }
  if (l.modules.empty()) l.modules = {{0, 0}, {1, 0}};
  return l;
}

}  // namespace sign
