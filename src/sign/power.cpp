#include "sign/power.h"

#include <algorithm>
#include <cmath>

namespace sign {

namespace {
// The sag back-off and recovery, as rates per 16 ms (the first firmware's picture period, where they were set).
constexpr float kSagStepMs = 16.0f;
constexpr float kSagKeep = 0.9f;       // of the factor, per step while the bus sags
constexpr float kSagRecover = 0.01f;   // added per step once it is back
constexpr float kSagFloor = 0.25f;
constexpr uint32_t kMaxGapMs = 100;    // a longer gap between calls counts as this, so a stall can't jump the recovery
}  // namespace

void PortPower::bus(float v, uint32_t now) {
  if (v < cfg_.off_v) {
    if (state_ == State::on) {
      state_ = State::waiting;
      ++drops_;
    }
    above_ = false;
    return;
  }
  if (v >= cfg_.on_v) {
    if (!above_) {
      above_ = true;
      above_since_ = now;
    }
  } else {
    above_ = false;  // between the thresholds: hold the state, restart the settle time
  }
  if (state_ == State::waiting && above_ && have_presence_ && now - above_since_ >= cfg_.settle_ms) {
    state_ = State::on;
    live_ = present_;
  }
}

void PortPower::presence(uint8_t mask, uint32_t) {
  present_ = mask;
  have_presence_ = true;
  if (state_ == State::on && (live_ & ~mask)) {
    lost_ = live_ & ~mask;
    state_ = State::fault;
  } else if (state_ == State::fault && (live_ & ~mask) == 0) {
    lost_ = 0;
    state_ = State::waiting;
  }
}

void PortPower::clear_fault() {
  if (state_ == State::fault) {
    lost_ = 0;
    state_ = State::waiting;
  }
}

float Governor::update(uint32_t now, bool on, float v, float worst) {
  float steps = have_last_ ? static_cast<float>(std::min(now - last_ms_, kMaxGapMs)) / kSagStepMs : 0.0f;
  have_last_ = true;
  last_ms_ = now;
  if (on && !was_on_) on_since_ = now;
  was_on_ = on;
  if (!on) {
    factor_ = 0.0f;
    return factor_;
  }
  float ramp = cfg_.ramp_ms ? std::min(1.0f, static_cast<float>(now - on_since_) / cfg_.ramp_ms) : 1.0f;
  if (v < cfg_.sag_v) {
    sag_ = std::max(kSagFloor, sag_ * std::pow(kSagKeep, steps));
  } else {
    sag_ = std::min(1.0f, sag_ + kSagRecover * steps);
  }
  float cap = worst > cfg_.cap_amps ? cfg_.cap_amps / worst : 1.0f;
  factor_ = std::min(ramp, std::min(sag_, cap));
  return factor_;
}

}  // namespace sign
