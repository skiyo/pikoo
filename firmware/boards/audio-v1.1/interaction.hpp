// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstdint>

namespace board::round {
enum class Phase { Boot, Connecting, Greeting, Chat, Farewell, Offline, Standby };
enum class Prompt { None, Hello, Awake, Goodbye, Ringback, Connected };
constexpr unsigned PromptMask = 7;
constexpr uint64_t RingbackPeriodMs = 5000;
enum class Microphone { Off, LocalWake, Live };

constexpr const char *name(Phase phase) {
  switch (phase) {
  case Phase::Boot: return "boot";
  case Phase::Connecting: return "connecting";
  case Phase::Greeting: return "greeting";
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
  static constexpr uint64_t ConnectMs = 15000;
  static constexpr uint64_t QuietMs = 30000;

  void start(uint64_t now) { last_activity_ = now; }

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
} // namespace board::round
