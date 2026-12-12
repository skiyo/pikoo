#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace board::rgb {
constexpr unsigned Pixels = 7;
constexpr uint8_t MaxChannel = 46; // 18% of 255, rounded down.
constexpr uint64_t TestDurationMs = 5000;
constexpr unsigned RefreshMs = 4;
constexpr unsigned Substeps = 256;

template <typename Channel> struct Rgb {
  Channel r = 0, g = 0, b = 0;
  bool operator==(const Rgb &other) const {
    return r == other.r && g == other.g && b == other.b;
  }
};
using Color = Rgb<uint8_t>;
using Light = Rgb<uint16_t>;
using Frame = std::array<Color, Pixels>;
using LightFrame = std::array<Light, Pixels>;

// Keep fractional brightness through the animation. Stagger the residual
// phases around the ring so adjacent pulses do not step in unison.
class Dither {
public:
  Dither() {
    for (unsigned i = 0; i < Pixels; ++i) {
      const auto phase = i * Substeps / Pixels;
      residual_[i] = {uint8_t(phase), uint8_t(phase + Substeps / 3),
                      uint8_t(phase + 2 * Substeps / 3)};
    }
  }

  Frame next(const LightFrame &frame) {
    auto quantize = [](uint16_t value, uint8_t &residual) {
      const unsigned accumulated = std::min<unsigned>(value, MaxChannel * Substeps) + residual;
      residual = accumulated % Substeps;
      return uint8_t(accumulated / Substeps);
    };
    Frame pixels;
    for (unsigned i = 0; i < Pixels; ++i) {
      pixels[i] = {quantize(frame[i].r, residual_[i].r),
                   quantize(frame[i].g, residual_[i].g),
                   quantize(frame[i].b, residual_[i].b)};
    }
    return pixels;
  }

private:
  Frame residual_{};
};

enum class PhotoStage { Idle, Review, Paused, Sending };
enum class Feedback { None, Mute, Failure };
enum class Effect {
  Off, Standby, Connecting, Listening, Thinking, Speaking, Preview,
  Shutter, Review, Sending, Mute, Failure, Colors
};

struct Snapshot {
  unsigned idle_percent=100;
  bool enabled = false, ready = false, screen_visible = false;
  bool connecting = false, microphone = false, thinking = false;
  float speaker = 0;
  // The camera producer supplies only the current, session-owned operation.
  // LCD demos do not publish camera state.
  bool preview = false;
  PhotoStage photo = PhotoStage::Idle;
  uint64_t shutter_at = 0;
  Feedback feedback = Feedback::None;
  uint64_t feedback_at = 0;
};

constexpr std::array<std::string_view, 13> EffectNames{
    "off", "standby", "connecting", "listening", "thinking", "speaking",
    "preview", "shutter", "review", "sending", "mute", "failure", "colors"};
constexpr auto name(Effect effect) {
  return EffectNames[static_cast<unsigned>(effect)];
}

inline bool recent(uint64_t now, uint64_t at, uint64_t duration) {
  return at && now >= at && now - at < duration;
}

inline Effect choose(const Snapshot &state, uint64_t now) {
  if (!state.enabled || !state.ready)
    return Effect::Off;
  if (recent(now, state.shutter_at, 240))
    return Effect::Shutter;
  if (state.feedback == Feedback::Failure &&
      recent(now, state.feedback_at, 540))
    return Effect::Failure;
  if (state.feedback == Feedback::Mute && recent(now, state.feedback_at, 450))
    return Effect::Mute;
  if (state.photo == PhotoStage::Sending)
    return Effect::Sending;
  if (state.speaker > 0.003f)
    return Effect::Speaking;
  if (state.thinking)
    return Effect::Thinking;
  if (state.connecting)
    return Effect::Connecting;
  if (state.photo == PhotoStage::Review || state.photo == PhotoStage::Paused)
    return Effect::Review;
  if (state.preview)
    return Effect::Preview;
  if (state.microphone)
    return Effect::Listening;
  return state.screen_visible ? Effect::Standby : Effect::Off;
}

namespace detail {
constexpr Color Warm{255, 155, 75}, Ice{98, 195, 255}, Mint{42, 255, 142},
    Lilac{202, 108, 255}, White{255, 255, 255}, Amber{255, 93, 0};

inline Light scale(Color color, float intensity) {
  auto channel = [intensity](uint8_t value) {
    return uint16_t(std::min<unsigned>(
        MaxChannel * Substeps, unsigned(value * intensity * Substeps + 0.5f)));
  };
  return {channel(color.r), channel(color.g), channel(color.b)};
}
inline float breath(uint64_t elapsed, uint64_t period) {
  constexpr float tau = 6.283185307f;
  return (1.0f - std::cos(tau * float(elapsed % period) / period)) * 0.5f;
}
inline float pulse(uint64_t elapsed, uint64_t duration) {
  return elapsed < duration ? breath(elapsed, duration) : 0.0f;
}
inline void opposing(LightFrame &frame, unsigned first, Light color) {
  frame[first] = frame[first + 3] = color;
}

inline LightFrame preview_colors(uint64_t elapsed) {
  LightFrame frame{};
  constexpr Color channels[]{{255, 0, 0}, {0, 255, 0}, {0, 0, 255}};
  if (elapsed < 2400) {
    const auto step = elapsed / 800;
    frame.fill(scale(channels[step], 0.12f * pulse(elapsed % 800, 800)));
  } else if (elapsed < 4780) {
    const auto chase = elapsed - 2400;
    frame[chase / 340] = scale(White, 0.12f * pulse(chase % 340, 340));
  }
  return frame;
}
} // namespace detail

inline LightFrame decoration(const Snapshot &state, Effect effect, uint64_t now,
                             uint64_t elapsed) {
  using namespace detail;
  LightFrame frame{};
  switch (effect) {
  case Effect::Off:
    return frame;
  case Effect::Standby:
    frame.fill(scale(Warm, (0.018f + 0.042f * breath(elapsed, 4800)) * state.idle_percent / 100.f));
    break;
  case Effect::Connecting:
    opposing(frame, 0, scale(Ice, 0.025f + 0.08f * breath(elapsed, 2000)));
    break;
  case Effect::Thinking:
    frame.fill(scale(Lilac, 0.025f + 0.075f * breath(elapsed, 3000)));
    break;
  case Effect::Speaking:
    frame.fill(scale(Ice, 0.035f + 0.135f * std::min(1.0f, state.speaker * 8)));
    break;
  case Effect::Shutter:
    frame.fill(scale(White, 0.12f * pulse(now - state.shutter_at, 240)));
    break;
  case Effect::Review:
    opposing(frame, 0, scale(Warm, 0.03f));
    break;
  case Effect::Sending: {
    const auto phase = (elapsed % 2600) * Pixels;
    const unsigned head = phase / 2600;
    const float between = float(phase % 2600) / 2600;
    frame[head] = scale(Lilac, 0.14f * (1.0f - between));
    frame[(head + 1) % Pixels] = scale(Lilac, 0.14f * between);
    break;
  }
  case Effect::Mute:
    frame.fill(scale(Amber, 0.12f * pulse(now - state.feedback_at, 450)));
    break;
  case Effect::Failure: {
    const auto at = now - state.feedback_at;
    frame.fill(scale(Amber, 0.14f * pulse(at < 360 ? at : at - 360, 180)));
    break;
  }
  case Effect::Colors:
    return preview_colors(elapsed);
  case Effect::Listening:
  case Effect::Preview:
    break;
  }

  return frame;
}

inline void indicate(LightFrame &frame, const Snapshot &state, Effect effect,
                     uint64_t now) {
  using namespace detail;
  if (effect == Effect::Off || effect == Effect::Colors)
    return;
  if (state.microphone) {
    const auto green = scale(Mint, 0.04f + 0.09f * breath(now, 2400));
    if (effect == Effect::Listening && !state.preview)
      frame.fill(green);
    else
      opposing(frame, 0, green);
  }
  if (state.preview)
    opposing(frame, 1, scale(White, 0.06f));
}

inline Snapshot test_state(Effect effect, uint64_t at, uint64_t elapsed) {
  Snapshot state;
  state.enabled = state.ready = true;
  state.screen_visible = effect == Effect::Standby;
  state.connecting = effect == Effect::Connecting;
  state.microphone = effect == Effect::Listening || effect == Effect::Speaking ||
                     effect == Effect::Preview || effect == Effect::Thinking;
  state.thinking = effect == Effect::Thinking;
  if (effect == Effect::Speaking)
    state.speaker = 0.02f + 0.1f * detail::breath(elapsed, 1000);
  state.preview = effect == Effect::Preview;
  if (effect == Effect::Review)
    state.photo = PhotoStage::Review;
  if (effect == Effect::Sending)
    state.photo = PhotoStage::Sending;
  if (effect == Effect::Shutter) {
    state.shutter_at = at;
    state.photo = PhotoStage::Review;
  }
  if (effect == Effect::Mute || effect == Effect::Failure) {
    state.feedback = effect == Effect::Mute ? Feedback::Mute : Feedback::Failure;
    state.feedback_at = at;
  }
  return state;
}
} // namespace board::rgb
