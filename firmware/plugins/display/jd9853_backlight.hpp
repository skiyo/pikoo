// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <atomic>
#include <cstdint>

namespace board::lcd147 {
// All changes are serialized by the driver's light_mutex. Readers (camera,
// touch, USB) may observe the gate without waiting on a display transfer.
template<class Output> class Backlight {
  enum class State { Unknown, HeldLow, Lit, Fault };
  std::atomic<State> state{State::Unknown};
  bool frame_ready = false;
  int duty = -1;
  bool dark() {
    if (held_low()) return true;
    state = State::Unknown;
    duty = -1;
    if (pin.clamp_low()) {
      state = State::HeldLow;
      return true;
    }
    ++errors;
    state = State::Fault;
    return false;
  }

public:
  Output pin;
  std::atomic<uint32_t> errors{0};
  bool held_low() const { return state == State::HeldLow && pin.low(); }
  bool visible() const { return state == State::Lit; }

  // Sleep, disable, or fault invalidates the previous scanout. Neither a
  // brightness change nor a wake command may light a blank or stale frame.
  bool blank() {
    frame_ready = false;
    return dark();
  }
  bool brightness(int percent) {
    if (!frame_ready || percent == 0) return dark();
    if (visible() && duty == percent) return true;
    if (pin.pwm(percent)) {
      duty = percent;
      state = State::Lit;
      return true;
    }
    ++errors;
    state = State::Fault;
    blank();
    return false;
  }
  bool present(int percent) {
    frame_ready = true;
    return brightness(percent);
  }
};
} // namespace board::lcd147
