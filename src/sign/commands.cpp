#include "sign/commands.h"

namespace sign {

namespace {
std::string_view trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) s.remove_suffix(1);
  return s;
}

// The nearest free chain position on a port; used: bit c set when position c is taken.
int nearest_free(uint8_t used) {
  int c = 0;
  while (c < kMaxChain && (used >> c) & 1) ++c;
  return c;
}
}  // namespace

void split_command(std::string_view line, std::string& verb, std::string& rest) {
  line = trim(line);
  size_t sp = line.find(' ');
  verb = std::string(line.substr(0, sp));
  rest = sp == std::string_view::npos ? std::string() : std::string(trim(line.substr(sp + 1)));
}

bool parse_layout(std::string_view args, Layout& out) {
  Layout l = out;
  l.modules.clear();
  uint8_t used[kPorts] = {0, 0, 0, 0};
  int line = 0, col = 0;
  bool line_empty = true;
  args = trim(args);
  while (!args.empty()) {
    if (args.front() == '/') {
      if (line_empty) return false;
      ++line;
      col = 0;
      line_empty = true;
      args = trim(args.substr(1));
      continue;
    }
    char c = args.front();
    if (c < '0' || c >= '0' + kPorts) return false;
    int port = c - '0';
    args.remove_prefix(1);
    int pos = nearest_free(used[port]);
    if (!args.empty() && args.front() == '.') {
      args.remove_prefix(1);
      if (args.empty() || args.front() < '0' || args.front() >= '0' + kMaxChain) return false;
      pos = args.front() - '0';
      args.remove_prefix(1);
    }
    bool rot = !args.empty() && args.front() == 'r';
    if (rot) args.remove_prefix(1);
    if (pos >= kMaxChain || (used[port] >> pos) & 1) return false;
    if (!args.empty() && args.front() != ' ' && args.front() != '\t' && args.front() != '/') return false;
    used[port] = static_cast<uint8_t>(used[port] | 1u << pos);
    Placement p{static_cast<uint8_t>(port), static_cast<uint8_t>(pos)};
    p.col = static_cast<uint16_t>(col);
    p.line = static_cast<uint8_t>(line);
    p.rot180 = rot;
    l.modules.push_back(p);
    col += l.type.cells;
    line_empty = false;
    args = trim(args);
  }
  if (l.modules.empty() || line_empty) return false;
  out = l;
  return true;
}

std::string format_layout(const Layout& l) {
  std::string s;
  uint8_t used[kPorts] = {0, 0, 0, 0};
  for (size_t i = 0; i < l.modules.size(); ++i) {
    const Placement& p = l.modules[i];
    if (i) s += p.line != l.modules[i - 1].line ? " / " : " ";
    s += static_cast<char>('0' + p.port);
    if (p.port < kPorts && p.chain_pos < kMaxChain) {
      if (p.chain_pos != nearest_free(used[p.port])) {
        s += '.';
        s += static_cast<char>('0' + p.chain_pos);
      }
      used[p.port] = static_cast<uint8_t>(used[p.port] | 1u << p.chain_pos);
    }
    if (p.rot180) s += 'r';
  }
  return s;
}

Layout layout_from_presence(uint8_t mask, int ports_on_board, const ModuleType& type) {
  Layout l;
  l.type = type;
  for (int p = 0; p < ports_on_board; ++p) {
    if (mask & (1u << p)) l.modules.push_back({static_cast<uint8_t>(p), 0});
  }
  if (l.modules.empty()) l.modules = {{0, 0}, {1, 0}};
  for (size_t m = 0; m < l.modules.size(); ++m) l.modules[m].col = static_cast<uint16_t>(m * type.cells);
  return l;
}

}  // namespace sign
