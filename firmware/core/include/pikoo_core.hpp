#pragma once
#include "pikoo_playback.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <memory>
#include <new>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace pikoo {
// A producer may refill a queue while it is consumed. Always return control to
// receive/cancel handling instead of draining an indefinitely nonempty stream.
template<class Pop,class Consume>
unsigned pump_bounded(unsigned limit,Pop pop,Consume consume) {
  unsigned count=0;
  while(count<limit&&pop()){consume();++count;}
  return count;
}
// 24 -> 16 kHz rational FIR resampler. Filter at 48 kHz, 2x interpolation,
// then 3x decimation. State crosses packet boundaries; no pitch change.
class Resampler {
public:
  Resampler() {
    double sum = 0;
    for (int i = 0; i < 63; ++i) {
      const double x = i - 31, fc = 0.15;
      double h = (x == 0 ? 2 * fc : std::sin(2 * M_PI * fc * x) / (M_PI * x));
      h *= 0.42 - 0.5 * std::cos(2 * M_PI * i / 62) +
           0.08 * std::cos(4 * M_PI * i / 62);
      taps_[i] = h;
      sum += h;
    }
    for (auto &t : taps_)
      t *= 2 / sum;
  }
  void reset() {
    history_.fill(0);
    cursor_ = phase_ = 0;
  }
  std::vector<int16_t> process(const int16_t *pcm, size_t n) {
    std::vector<int16_t> out;
    process(pcm, n, out);
    return out;
  }
  void process(const int16_t *pcm, size_t n, std::vector<int16_t> &out) {
    out.clear();
    out.reserve((n * 2 + 2) / 3);
    for (size_t i = 0; i < n; ++i)
      for (int up = 0; up < 2; ++up) {
        history_[cursor_] = up == 0 ? pcm[i] : 0;
        if (phase_ == 0) {
          float v = 0;
          // Half the interpolated history is zero. Select the active phase,
          // and wrap by subtraction instead of dividing inside every FIR tap.
          size_t at = (cursor_ + 63 - up) % 63;
          for (size_t k = up; k < 63; k += 2) {
            v += taps_[k] * history_[at];
            at = at >= 2 ? at - 2 : at + 61;
          }
          out.push_back(static_cast<int16_t>(std::clamp(v, -32768.f, 32767.f)));
        }
        cursor_ = (cursor_ + 1) % 63;
        phase_ = (phase_ + 1) % 3;
      }
  }

private:
  std::array<float, 63> taps_{};
  std::array<int16_t, 63> history_{};
  size_t cursor_ = 0, phase_ = 0;
};

class Session {
public:
  enum class State {
    Idle,
    Connecting,
    Listening,
    Speaking,
    Thinking,
    Muted,
    Offline,
    Occupied,
    AuthError
  };
  State state = State::Idle;
  uint64_t last_activity = 0;
  bool ready = false;
  void wake(uint64_t now) {
    if (state == State::Muted || state == State::AuthError)
      return;
    state = State::Connecting;
    ready = false;
    last_activity = now;
  }
  void voice_ready(uint64_t now) {
    if (state == State::Connecting) {
      ready = true;
      state = State::Listening;
      last_activity = now;
    }
  }
  void mute() {
    ready = false;
    state = State::Muted;
  }
  void stop() {
    ready = false;
    state = State::Idle;
  }
  bool upload() const {
    return ready && (state == State::Listening || state == State::Speaking ||
                     state == State::Thinking);
  }
  bool idle_due(uint64_t now, bool playback, bool companion = false) const {
    return !companion && upload() && !playback && now >= last_activity &&
           now - last_activity >= 30000;
  }
};
} // namespace pikoo
