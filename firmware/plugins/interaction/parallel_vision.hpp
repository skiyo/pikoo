// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstdint>

namespace pikoo::camera_companion {
enum class VisionStage : uint8_t {
  Idle, WaitingNetwork, Queued, Encoding, Uploading, WaitingResult,
  Completed, Failed, Cancelled
};
constexpr const char *name(VisionStage stage) {
  constexpr const char *names[] = {"idle", "waiting_network", "queued", "encoding",
      "uploading", "waiting_result", "completed", "failed", "cancelled"};
  return names[unsigned(stage)];
}

// Every memory measurement is in bytes. Initial conservative guardrails,
// exposed in diagnostics for calibration on the target board.
struct Resources {
  uint32_t internal, largest, psram, queued, slots;
  bool admit(bool parallel) const {
    return internal >= (parallel ? 48u : 24u) * 1024 &&
           largest >= (parallel ? 12u : 6u) * 1024 &&
           psram >= (parallel ? 768u : 384u) * 1024 &&
           (!slots || queued * 4 < slots * (parallel ? 1u : 2u));
  }
};

// Only the session task owns delivery. A voice hangup revokes permission
// without invalidating the photographed image or the confirmed HTTP request.
class PhotoVoice {
public:
  bool preparing = false, blocked = false, offered = false;
  uint64_t submitted = 0, first_voice = 0;
  uint32_t epoch = 0;

  void confirm(bool standalone) {
    preparing = standalone && !blocked;
    offered = false;
    submitted = first_voice = epoch = 0;
  }
  void hangup() {
    blocked = true;
    preparing = false;
    submitted = first_voice = epoch = 0;
  }
  void user_start() { blocked = false; preparing = false; }
  bool can_offer(bool connected, bool idle) const {
    return connected && !blocked && !offered && (preparing || idle);
  }
  void offer(uint64_t at, uint32_t connection) {
    submitted = at;
    epoch = connection;
    offered = true;
  }
  bool observe(uint64_t at, uint32_t connection, bool accepted) {
    if (!accepted || !submitted || epoch != connection || first_voice || blocked)
      return false;
    first_voice = at;
    return true;
  }
  bool drained(uint32_t connection, bool empty) const {
    return submitted && first_voice && epoch == connection && empty && !blocked;
  }
  bool timed_out(uint64_t at) const {
    return submitted && at >= submitted + 15000;
  }
};
} // namespace pikoo::camera_companion
