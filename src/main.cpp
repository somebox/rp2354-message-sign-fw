// RP2354 message sign: a Pico 2 on the Pico carrier driving 5x7 modules, side by side or in lines.
//
// Each frame marquee draws the picture into a canvas; it becomes LED duties (marquee's LevelMap: brightness,
// gamma, floor; then the safety factor), then the two PIO word streams, which DMA feeds to the scan without the
// CPU. Ports go on only when the bus is up (BUS_SENSE) and come off at once when it sags; PSENSE is checked
// once a second.
// USB serial takes commands: send "help".

#include <Arduino.h>
#include <hardware/clocks.h>
#include <marquee.h>
#include <pico/platform.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "demo.h"
#include "hw/board.h"
#include "hw/power_io.h"
#include "hw/scan.h"
#include "sign/commands.h"
#include "sign/duty.h"
#include "sign/frame.h"
#include "sign/power.h"

namespace {

constexpr uint32_t kPresenceMs = 1000;      // PSENSE with the ports on (each read blanks for ~20 us)
constexpr uint32_t kPresenceOffMs = 100;    // and with them off
constexpr uint32_t kLongPressMs = 800;

const sign::PortPower::Config kPower;  // BUS_SENSE thresholds: on at 2.25 V, off below 2.2 V (pin)

hw::Scan scan;
sign::Layout layout;
marquee::Tiling tiling;  // the layout as marquee sees it: which module shows which cells
sign::Timing timing;
sign::PortPower power(kPower);
sign::Governor governor;
std::unique_ptr<marquee::Player> player;
marquee::Canvas canvas;
marquee::Playlist playlist;
marquee::Rng rng(0x5EED);
std::vector<std::vector<uint8_t>> duty;

enum class Content { demo, user, test };
Content content = Content::demo;
marquee::LevelMap levels(2.2f, 128, 1);  // gamma, brightness, floor
bool layout_auto = true;
bool layout_from_boot = false;
bool ports_held_off = false;
bool ports_said_on = false;  // "ports on" was printed and "ports off" hasn't been since
float worst_amps = 0;
uint32_t last_frame = 0, last_presence = 0, pictures = 0;
uint32_t render_us_max = 0, render_us_sum = 0, renders = 0;  // since the last status
std::string line;
bool pressed = false;
uint32_t press_start = 0;
int test_index = -1;

const char* const kTests[] = {"test-cols", "test-rows", "test-cells", "test-levels", "test-fill", "test-tiles",
                              "test-gaps"};

void load_demo() {
  playlist.clear();
  for (const char* item : demo::kItems) playlist.add(item);
  content = Content::demo;
}

void next_message() {
  if (playlist.empty()) load_demo();
  player->play(playlist.next(rng), millis());
  for (const std::string& w : player->message().warnings) Serial.printf("markup: %s\n", w.c_str());
}

void apply_layout(const sign::Layout& l) {
  layout = l;
  scan.configure(layout, timing);  // restarts on the blank frame
  marquee::Geometry g = sign::geometry(layout);
  tiling = sign::tiling(layout);
  player.reset(new marquee::Player(g, &marquee::fonts::classic5x7));
  if (!player->set_tiling(tiling)) Serial.println("layout: modules overlap");
  player->set_monochrome(true);
  player->set_seed(rng.next());
  canvas.resize(g);
  duty.assign(layout.modules.size(), std::vector<uint8_t>(layout.type.rows() * layout.type.columns(), 0));
  next_message();
}

void play_now(const std::string& markup, Content kind) {
  playlist.clear();
  playlist.add(markup);
  content = kind;
  next_message();
}

// PSENSE with the ports Hi-Z: a few microseconds of blank once a second while the ports are on.
void check_presence(uint32_t now) {
  bool was_on = hw::ports_on();
  if (was_on) {
    scan.stop();
    hw::set_ports(false);
    busy_wait_us(10);  // the OE lines settle through the module's pull-up
  }
  uint8_t mask = hw::read_presence();
  power.presence(mask, now);
  if (was_on) {
    if (power.want_on() && !ports_held_off && hw::set_ports(true, kPower.off_v)) busy_wait_us(2);
    scan.start();  // a full shift and latch before OE goes low again
  }
  if (layout_auto && !layout_from_boot) {
    layout_from_boot = true;
    sign::Layout l = sign::layout_from_presence(mask, board::kPortsOnBoard, sign::k5x7);
    l.gap_y = layout.gap_y;
    l.mirror_x = layout.mirror_x;
    l.mirror_y = layout.mirror_y;
    apply_layout(l);
  }
}

// Says once that the ports are off, and why. The BUS_SENSE timer and the presence check turn them off
// themselves, so this goes by whether they are on, not by who turned them off.
void say_ports_off() {
  if (!ports_said_on || hw::ports_on()) return;
  ports_said_on = false;
  const char* why = power.state() == sign::PortPower::State::fault ? "a port lost power"
                    : ports_held_off                               ? "command"
                                                                   : "the bus sagged";
  Serial.printf("ports off (%s)\n", why);
}

void update_ports(uint32_t now) {
  float v = hw::bus_pin_volts();
  power.bus(v, now);
  say_ports_off();
  bool want = power.want_on() && !ports_held_off;
  if (want && !hw::ports_on() && v >= kPower.on_v) {
    scan.stop();
    scan.show_blank();
    bool on = hw::set_ports(true, kPower.on_v);
    if (on) busy_wait_us(10);
    scan.start();
    if (on) {
      ports_said_on = true;
      Serial.printf("ports on (bus %.2f V)\n", v * 2);
    }
  } else if (!want && hw::ports_on()) {
    hw::set_ports(false);
    say_ports_off();
  }
}

void render(uint32_t now) {
  uint32_t t0 = micros();
  player->update(now, canvas);
  if (player->done()) next_message();
  std::vector<float> amps(layout.modules.size());
  std::vector<const uint8_t*> ptrs(layout.modules.size());
  const int n = layout.type.rows() * layout.type.columns();
  for (size_t m = 0; m < layout.modules.size(); ++m) {
    sign::module_duty(canvas, tiling, static_cast<int>(m), levels, duty[m].data());
    amps[m] = sign::module_amps(duty[m].data(), layout.type);
  }
  float worst = sign::worst_port_amps(layout, amps);
  float f = governor.update(now, hw::ports_on(), hw::bus_pin_volts(), worst);
  worst_amps = worst * f;
  for (size_t m = 0; m < layout.modules.size(); ++m) {
    sign::scale_duty(duty[m].data(), n, f);
    ptrs[m] = duty[m].data();
  }
  sign::pack_frame(layout, ptrs, scan.back());
  scan.present();
  ++pictures;
  uint32_t us = micros() - t0;
  render_us_max = std::max(render_us_max, us);
  render_us_sum += us;
  ++renders;
}

void print_status() {
  const char* states[] = {"waiting for the bus", "on", "fault"};
  float v = hw::bus_pin_volts();
  Serial.printf("bus %.2f V (pin %.3f V), ports %s, power %s, trips %lu, drops %lu\n", v * 2, v,
                hw::ports_on() ? "on" : "off", states[static_cast<int>(power.state())],
                static_cast<unsigned long>(hw::bus_trips()), static_cast<unsigned long>(power.bus_drops()));
  Serial.printf("present 0x%x, live 0x%x, lost 0x%x%s\n", power.present(), power.live(), power.lost(),
                ports_held_off ? ", held off by command" : "");
  Serial.printf("layout %s: %s, %d x %d cells", sign::format_layout(layout).c_str(), layout.type.name,
                layout.cells_across(), layout.lines());
  if (layout.lines() > 1) Serial.printf(", gap %u rows", layout.gap_y);
  Serial.printf("%s%s%s\n", layout.mirror_x ? ", mirror x" : "", layout.mirror_y ? ", mirror y" : "",
                layout_auto ? ", from PSENSE" : "");
  double us = sign::frame_us(layout, timing);
  Serial.printf("scan: LSB %lu ns, %.0f us a frame, ~%.0f Hz; sys %lu MHz\n", static_cast<unsigned long>(timing.lsb_ns),
                us, 1e6 / us, static_cast<unsigned long>(clock_get_hz(clk_sys) / 1000000));
  Serial.printf("brightness %u, gamma %.2f, floor %u, factor %.2f, worst port %.3f A (cap %.2f A), pictures %lu\n",
                levels.brightness(), levels.gamma(), levels.floor(), governor.factor(), worst_amps,
                governor.config().cap_amps, static_cast<unsigned long>(pictures));
  Serial.printf("a picture every %lu ms: %lu us on average, %lu us at most, since the last status\n",
                static_cast<unsigned long>(sign::kPictureMs), static_cast<unsigned long>(renders ? render_us_sum / renders : 0),
                static_cast<unsigned long>(render_us_max));
  render_us_max = render_us_sum = renders = 0;
  Serial.printf("chip RP2350 version %u\n", rp2350_chip_version());
}

void print_help() {
  Serial.print(
      "msg <markup>     show this message (loops)\n"
      "add <markup>     add a message to the loop\n"
      "demo             back to the demo\n"
      "bright <0-255>   brightness\n"
      "gamma <1-3>      level to duty curve (default 2.2)\n"
      "floor <0-64>     the lowest duty anything lit gets (default 1)\n"
      "test <cols|rows|cells|levels|fill|tiles|gaps|off>   bring-up patterns (fill: every LED on)\n"
      "layout auto | <modules>   ports in reading order, '/' between lines, 'r' upside down, '.n' chain place:\n"
      "                 '0 1' side by side, '0 0' chained on port 0, '0 / 1r' port 1 below, upside down\n"
      "gap <0-20>       unlit rows between lines (5: butted 5x7 boards)\n"
      "mirror <none|x|y|xy>      flip columns or rows (bring-up)\n"
      "lsb <ns>         bit-plane 0 time, >= 100\n"
      "cap <amps>       per-port current cap\n"
      "ports <on|off>   'on' clears a fault or a hold; 'off' holds them off\n"
      "status, help\n");
}

void handle(const std::string& text) {
  std::string verb, rest;
  sign::split_command(text, verb, rest);
  if (verb == "msg" && !rest.empty()) {
    play_now(rest, Content::user);
  } else if (verb == "add" && !rest.empty()) {
    if (content != Content::user) playlist.clear();
    content = Content::user;
    playlist.add(rest);
    Serial.printf("%u messages\n", static_cast<unsigned>(playlist.size()));
  } else if (verb == "demo") {
    load_demo();
    next_message();
  } else if (verb == "bright") {
    int b = atoi(rest.c_str());
    if (!rest.empty()) {
      levels.set_brightness(static_cast<uint8_t>(b < 0 ? 0 : b > 255 ? 255 : b));
    } else {
      Serial.println("bright: 0 to 255");
    }
  } else if (verb == "gamma") {
    float g = static_cast<float>(atof(rest.c_str()));
    if (g >= 1.0f && g <= 3.0f) {
      levels.set_gamma(g);
    } else {
      Serial.println("gamma: 1 to 3");
    }
  } else if (verb == "floor") {
    int f = atoi(rest.c_str());
    if (!rest.empty() && f >= 0 && f <= 64) {
      levels.set_floor(static_cast<uint8_t>(f));
    } else {
      Serial.println("floor: 0 to 64");
    }
  } else if (verb == "test") {
    if (rest == "off") {
      load_demo();
      next_message();
    } else {
      play_now("{anim:test-" + rest + "}", Content::test);
    }
  } else if (verb == "layout") {
    sign::Layout l = layout;
    if (rest == "auto") {
      layout_auto = true;
      layout_from_boot = false;  // taken again at the next presence check
    } else if (sign::parse_layout(rest, l)) {
      layout_auto = false;
      apply_layout(l);
    } else {
      Serial.println("layout: ports in reading order, e.g. 'layout 0 1' or 'layout 0 / 1r'");
    }
  } else if (verb == "gap") {
    int n = atoi(rest.c_str());
    if (!rest.empty() && n >= 0 && n <= 20) {
      sign::Layout l = layout;
      l.gap_y = static_cast<uint8_t>(n);
      apply_layout(l);
    } else {
      Serial.println("gap: 0 to 20 rows");
    }
  } else if (verb == "mirror") {
    sign::Layout l = layout;
    l.mirror_x = rest.find('x') != std::string::npos;
    l.mirror_y = rest.find('y') != std::string::npos;
    apply_layout(l);
  } else if (verb == "lsb") {
    int ns = atoi(rest.c_str());
    if (ns >= 100 && ns <= 20000) {
      timing.lsb_ns = static_cast<uint32_t>(ns);
      scan.configure(layout, timing);
    } else {
      Serial.println("lsb: 100 to 20000 ns");
    }
  } else if (verb == "cap") {
    float a = static_cast<float>(atof(rest.c_str()));
    if (a > 0.05f && a <= 1.1f) {
      governor.set_cap(a);
    } else {
      Serial.println("cap: 0.05 to 1.1 A");
    }
  } else if (verb == "ports") {
    if (rest == "off") {
      ports_held_off = true;
    } else if (rest == "on") {
      ports_held_off = false;
      power.clear_fault();
    }
  } else if (verb == "status") {
    print_status();
  } else if (verb == "help" || verb == "?") {
    print_help();
  } else if (!verb.empty()) {
    Serial.printf("unknown command '%s': try help\n", verb.c_str());
  }
}

void read_serial() {
  while (Serial.available() > 0) {
    char c = static_cast<char>(Serial.read());
    if (c == '\n' || c == '\r') {
      if (!line.empty()) handle(line);
      line.clear();
    } else if (line.size() < 2000) {
      line += c;
    }
  }
}

// BOOTSEL: a short press skips to the next message, a long one steps through the test patterns.
void read_button(uint32_t now) {
  bool down = BOOTSEL;
  if (down && !pressed) {
    pressed = true;
    press_start = now;
  } else if (!down && pressed) {
    pressed = false;
    if (now - press_start >= kLongPressMs) {
      test_index = (test_index + 1) % static_cast<int>(sizeof(kTests) / sizeof(kTests[0]) + 1);
      if (test_index == static_cast<int>(sizeof(kTests) / sizeof(kTests[0]))) {
        test_index = -1;
        load_demo();
        next_message();
      } else {
        play_now(std::string("{anim:") + kTests[test_index] + "}", Content::test);
      }
    } else {
      next_message();
    }
  }
}

}  // namespace

void setup() {
  hw::power_begin(kPower.off_v);  // PORT_EN_N high before anything else
  Serial.begin(115200);
  load_demo();
  layout = sign::layout_from_presence(0, board::kPortsOnBoard, sign::k5x7);
  timing.sys_hz = clock_get_hz(clk_sys);
  if (!scan.begin(layout, timing)) Serial.println("scan: no room for the PIO programs in pio0");  // blank frame, ports off
  apply_layout(layout);
  rp2040.wdt_begin(1000);
}

void loop() {
  uint32_t now = millis();
  read_serial();
  if (now - last_presence >= (hw::ports_on() ? kPresenceMs : kPresenceOffMs)) {
    last_presence = now;
    check_presence(now);
  }
  update_ports(now);
  if (now - last_frame >= sign::kPictureMs) {
    last_frame = now;
    render(now);
  }
  static uint32_t last_button = 0;
  if (now - last_button >= 50) {
    last_button = now;
    read_button(now);
  }
  rp2040.wdt_reset();
}
