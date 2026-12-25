// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once
#include <atomic>
#include <cstdint>

namespace pikoo::camera_companion {
enum class Phase { Boot, Connecting, Connected, Chat, Reading, Farewell, Offline, Standby };
enum class Prompt { None, Ringback, Connected, Failure, End };
constexpr unsigned PromptMask = 7;
constexpr uint64_t RingbackPeriodMs = 5000;
enum class Microphone { Off, LocalWake, Live };

constexpr const char *name(Phase phase) {
  switch (phase) {
  case Phase::Boot: return "boot";
  case Phase::Connecting: return "connecting";
  case Phase::Connected: return "connected";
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
  None, Ringback, OpenLive, PlayConnected, Listen, Offline, Standby
};

struct ConnectionState {
  bool prompt_pending, prompt_played, network_down, live_ready;
  bool opening, can_connect, transport_ready;
  bool speech_drained = false;
};

// A single optional Live commentary, separate from user input, reply and
// delegation lifetimes. Session arms, Sender claims, AFE can always revoke.
// The permit also identifies the bounded *pre-input* PCM tail in Playback.
class Opening {
 public:
  void arm(uint32_t call, uint64_t mic_at) {
    permit_ = 0;
    sent_ = pending_ = 0;
    waiting_ = true;
    yielded_ = heard_ = false;
    due_ = mic_at + 3000;
    permit_ = call;
  }
  void cancel() { permit_ = 0; }
  bool poll(uint32_t call, uint64_t at, bool busy) {
    if (!waiting_ || !valid(call)) return false;
    if (busy || at > due_ + 500) { cancel(); return false; }
    if (at < due_) return false;
    waiting_ = false;
    pending_ = call;
    return true;
  }
  bool claim(uint32_t call, uint64_t now) {
    if (!valid(call) || pending_.exchange(0) != call ||
        now < due_ || now > due_ + 500 || !valid(call)) return false;
    sent_ = call;
    return valid(call);
  }
  bool valid(uint32_t call) const { return call && call == permit_; }
  bool sent(uint32_t call) const { return call && sent_ == call; }
  bool pre_input(uint32_t call, uint64_t at) const {
    return sent(call) && valid(call) && at <= due_ + 6000;
  }
  bool first_audio() {
    if (heard_) return false;
    heard_ = true;
    return true;
  }
  bool yield(uint32_t call, uint64_t at) {
    if (!sent(call) || valid(call) || yielded_ || at > due_ + 6000) return false;
    yielded_ = true;
    return true;
  }
 private:
  std::atomic<uint32_t> permit_{0}, pending_{0}, sent_{0};
  bool waiting_ = false, yielded_ = false, heard_ = false;
  std::atomic<uint64_t> due_{0};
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

  void reading() { phase_ = Phase::Reading; }

  void standby() {
    phase_ = Phase::Standby;
    ringback_at_ = 0;
  }

  void connect(uint64_t now, Prompt prompt) {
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
      // No cloud prompt is required. Session must start the hardware
      // successfully before it advertises a microphone or a video permit.
      return Action::Listen;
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
  bool upgraded_ = false;
  uint64_t deadline_ = 0;
  uint64_t ringback_at_ = 0;
};
} // namespace pikoo::camera_companion
