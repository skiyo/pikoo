// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once
#include <atomic>
#include <cstdint>

namespace pikoo::camera_companion {
enum class Phase { Boot, Connecting, Connected, Greeting, Chat, Preparing, Reading, Farewell, Offline, Standby };
enum class Prompt { None, Ringback, Connected, Shutter, Failure, End };
constexpr unsigned PromptMask = 7;
constexpr uint64_t RingbackPeriodMs = 5000;
enum class Microphone { Off, LocalWake, Live };

constexpr const char *name(Phase phase) {
  switch (phase) {
  case Phase::Boot: return "boot";
  case Phase::Connecting: return "connecting";
  case Phase::Connected: return "connected";
  case Phase::Greeting: return "greeting";
  case Phase::Preparing: return "preparing";
  case Phase::Reading: return "reading";
  case Phase::Chat: return "chat";
  case Phase::Farewell: return "farewell";
  case Phase::Offline: return "offline";
  case Phase::Standby: return "standby";
  }
  return "off";
}

constexpr Microphone microphone(Phase phase, bool muted, bool wake_ready,
                                bool live_ready) {
  if (muted)
    return Microphone::Off;
  if (phase == Phase::Standby && wake_ready)
    return Microphone::LocalWake;
  if (phase == Phase::Chat && live_ready)
    return Microphone::Live;
  return Microphone::Off;
}

class Inactivity {
public:
  // Count from the end of useful activity, independently of the dial budget.
  static constexpr uint64_t QuietMs = 20000;

  // The service sends a continuous stream, including quiet packets and
  // occasional low-level samples. Only audible output or transcribed
  // speech being played should extend a billed chat.
  static bool audible(bool queued, float speaker_rms, bool recent_text) {
    return queued && (speaker_rms >= .01f || recent_text);
  }

  void start(uint64_t now) { last_activity_ = now; }
  uint64_t age(uint64_t now) const {
    return now >= last_activity_ ? now - last_activity_ : 0;
  }

  bool due(uint64_t now, uint64_t addressed_at, bool speaking, bool working,
           bool finishing_input) {
    if (speaking || working)
      last_activity_ = now;
    if (addressed_at > last_activity_)
      last_activity_ = addressed_at;
    // Give an unsettled transcript time to be classified without letting a
    // continuous source of unrelated input prevent standby.
    return now >= last_activity_ &&
           now - last_activity_ >= QuietMs + (finishing_input ? 3000 : 0);
  }

private:
  uint64_t last_activity_ = 0;
};
enum class Action {
  None, Ringback, OpenLive, PlayConnected, Greet, Listen, Offline, Standby
};

struct ConnectionState {
  bool prompt_pending, prompt_played, network_down, live_ready;
  bool opening, can_connect, transport_ready;
  bool speech_drained = false;
};

class Policy {
public:
  static constexpr uint64_t ConnectMs = 20000;
  Phase phase() const { return phase_.load(); }
  uint64_t connect_deadline() const {
    return phase() == Phase::Connecting ? deadline_ : 0;
  }
  const char *connect_failure() const {
    return upgraded_ ? "live_start_timeout" : "connect_timeout";
  }

  void prepare_photo() { phase_ = Phase::Preparing; }
  void reading() { phase_ = Phase::Reading; }
  void camera_activity(uint64_t at) {
    if (phase() == Phase::Chat) quiet_.start(at);
  }

  void standby() {
    phase_ = Phase::Standby;
    ringback_at_ = 0;
  }

  void connect(uint64_t now, Prompt prompt) {
    received_ = false;
    upgraded_ = false;
    phase_ = Phase::Connecting;
    deadline_ = now + ConnectMs;
    ringback_at_ = prompt == Prompt::Ringback ? now + RingbackPeriodMs : 0;
  }

  // Wi-Fi, time sync, both TLS layers, WebSocket and session.started
  // share a single deadline. An upgrade never renews the budget.
  bool websocket_ready(uint64_t at) {
    if (phase() != Phase::Connecting || upgraded_ || at >= deadline_ ||
        at < deadline_ - ConnectMs)
      return false;
    upgraded_ = true;
    return true;
  }

  Action live_ready(uint64_t now) {
    if (phase() != Phase::Connecting)
      return Action::None;
    if (now >= deadline_) return Action::Offline;
    if (!ringback_at_)
      return Action::Listen;
    deadline_ = now + 3000;
    ringback_at_ = 0;
    phase_ = Phase::Connected;
    return Action::PlayConnected;
  }

  bool first_speech(uint64_t now) {
    if ((phase() != Phase::Greeting && phase() != Phase::Connected) ||
        received_ || now >= deadline_) return false;
    received_ = true;
    first_audio_ = now;
    // Early PCM must not extend the independent local cue deadline.
    if (phase() == Phase::Greeting) deadline_ = now + 10000;
    return true;
  }
  bool received() const { return received_; }
  void listen(uint64_t now) {
    quiet_.start(now);
    phase_ = Phase::Chat;
  }

  uint64_t quiet_ms(uint64_t now) const { return quiet_.age(now); }
  bool idle_due(uint64_t now, uint64_t addressed_at, bool speaking,
                bool working, bool finishing_input) {
    return phase() == Phase::Chat &&
           quiet_.due(now, addressed_at, speaking, working, finishing_input);
  }

  void offline(uint64_t now) {
    phase_ = Phase::Offline;
    deadline_ = now + 1800;
    ringback_at_ = 0;
  }

  void retire(uint64_t now) {
    phase_ = Phase::Farewell;
    deadline_ = now + 10000;
  }

  Action tick(uint64_t now, ConnectionState state) {
    switch (phase()) {
    case Phase::Connecting:
      if (now >= deadline_)
        return Action::Offline;
      if (ringback_at_ && now >= ringback_at_ && !state.prompt_pending) {
        ringback_at_ = now + RingbackPeriodMs;
        return Action::Ringback;
      }
      if (!state.opening && (ringback_at_ || !state.prompt_pending)) {
        if (!state.can_connect)
          return Action::Offline;
        if (state.transport_ready)
          return Action::OpenLive;
      }
      break;
    case Phase::Connected:
      if (state.network_down || !state.live_ready || now >= deadline_)
        return Action::Offline;
      if (state.prompt_pending)
        break;
      if (!state.prompt_played)
        return Action::Offline;
      phase_ = Phase::Greeting;
      deadline_ = (received_ ? first_audio_ : now) + 10000;
      return Action::Greet;
    case Phase::Greeting:
      if (state.network_down || !state.live_ready || now >= deadline_)
        return Action::Offline;
      if (received_ && state.speech_drained)
        return Action::Listen;
      break;
    case Phase::Farewell:
      if (state.speech_drained || state.network_down || !state.live_ready ||
          now >= deadline_)
        return Action::Standby;
      break;
    case Phase::Offline:
      if (now >= deadline_)
        return Action::Standby;
      break;
    default:
      break;
    }
    return Action::None;
  }

private:
  std::atomic<Phase> phase_{Phase::Boot};
  Inactivity quiet_;
  bool received_ = false, upgraded_ = false;
  uint64_t first_audio_ = 0;
  uint64_t deadline_ = 0;
  uint64_t ringback_at_ = 0;
};
} // namespace pikoo::camera_companion
