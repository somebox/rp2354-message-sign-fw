#pragma once
// Port power rules (board repo: the carrier review's firmware duties, DESIGN §3, reviews F6/F7/N11), as pure
// logic so they can be tested off the board.
//
// - PORT_EN_N stays high (ports Hi-Z) until BUS_SENSE has read above 2.25 V at the pin (bus 4.5 V) for a while.
//   Below 2.2 V (bus 4.4 V) the ports go off at once: the fast path is in the BUS_SENSE timer (hw/power_io).
//   This keeps the ports off on USB power alone.
// - PSENSE is read with the ports Hi-Z about once a second. A port that was live when the ports went on and
//   then reads absent has lost its module's power (a tripped PTC, which BUS_SENSE can't see, F6) or been
//   unplugged: the ports go off until it comes back, or until `ports on` clears the fault.

#include <cstdint>

namespace sign {

class PortPower {
 public:
  enum class State : uint8_t { waiting, on, fault };

  struct Config {
    float on_v = 2.25f;         // BUS_SENSE pin voltage to turn the ports on
    float off_v = 2.20f;        // and to turn them off
    uint32_t settle_ms = 200;   // the bus must stay above on_v this long first
  };

  PortPower() = default;
  explicit PortPower(const Config& c) : cfg_(c) {}

  // The latest BUS_SENSE pin voltage.
  void bus(float pin_v, uint32_t now_ms);
  // A presence reading (bit p = port p has a powered module), taken with the ports Hi-Z.
  void presence(uint8_t mask, uint32_t now_ms);
  // `ports on`: clear a fault (the ports still wait for the bus).
  void clear_fault();

  bool want_on() const { return state_ == State::on; }
  State state() const { return state_; }
  uint8_t present() const { return present_; }
  uint8_t live() const { return live_; }        // ports present when the ports last went on
  uint8_t lost() const { return lost_; }        // ports that went dark and caused the fault
  uint32_t bus_drops() const { return drops_; }

 private:
  Config cfg_;
  State state_ = State::waiting;
  bool above_ = false;
  uint32_t above_since_ = 0;
  uint8_t present_ = 0, live_ = 0, lost_ = 0;
  bool have_presence_ = false;
  uint32_t drops_ = 0;
};

// The safety factor on LED duty (1.0 = as drawn): a ramp after the ports go on, a back-off while the bus sags,
// and the per-port current cap.
//
// While the bus sags the factor falls by 10% every 16 ms, to 0.25 at the lowest; once the bus is back it
// recovers by 0.01 every 16 ms (1.2 s from 0.25 to full). Both follow the time between calls, so they don't
// depend on the picture rate.
class Governor {
 public:
  struct Config {
    uint32_t ramp_ms = 1000;
    float sag_v = 2.30f;        // pin voltage (bus 4.6 V): back off below it
    float cap_amps = 1.1f;      // per port (D15/D22); 1.0 A if the enclosure reaches 60 C (review F8)
  };

  Governor() = default;
  explicit Governor(const Config& c) : cfg_(c) {}

  // Call once a picture. worst_port_amps: the highest port current the picture would draw at factor 1.
  float update(uint32_t now_ms, bool ports_on, float pin_v, float worst_port_amps);
  float factor() const { return factor_; }
  const Config& config() const { return cfg_; }
  void set_cap(float amps) { cfg_.cap_amps = amps; }

 private:
  Config cfg_;
  bool was_on_ = false;
  uint32_t on_since_ = 0;
  bool have_last_ = false;
  uint32_t last_ms_ = 0;
  float sag_ = 1.0f;
  float factor_ = 0.0f;
};

}  // namespace sign
