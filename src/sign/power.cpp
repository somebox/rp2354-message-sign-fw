#include "sign/power.h"

#include <algorithm>

namespace sign {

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
  if (on && !was_on_) on_since_ = now;
  was_on_ = on;
  if (!on) {
    factor_ = 0.0f;
    return factor_;
  }
  float ramp = cfg_.ramp_ms ? std::min(1.0f, static_cast<float>(now - on_since_) / cfg_.ramp_ms) : 1.0f;
  if (v < cfg_.sag_v) {
    sag_ = std::max(0.25f, sag_ * 0.9f);
  } else {
    sag_ = std::min(1.0f, sag_ + 0.01f);
  }
  float cap = worst > cfg_.cap_amps ? cfg_.cap_amps / worst : 1.0f;
  factor_ = std::min(ramp, std::min(sag_, cap));
  return factor_;
}

}  // namespace sign
