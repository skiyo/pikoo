// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <atomic>
#include <cstdint>

// Unsigned differences allow the 32-bit millisecond clock to roll over.
// A pulse is progress through a loop, not just a valid task handle.
struct TaskPulse {
  std::atomic<uint32_t> last{0};
  std::atomic<bool> parked{false};
  void beat(uint64_t ms) { last = uint32_t(ms); parked = false; }
  void park() { parked = true; }
  bool late(uint64_t ms, uint32_t limit) const {
    if (parked) return false;
    const auto elapsed = int32_t(uint32_t(ms) - last.load());
    return elapsed > int32_t(limit);
  }
};
struct TaskHealth {
  TaskPulse capture, processing, playback, sender, display, live_rx, session;
  std::atomic<uint32_t> failures{0};
  enum Failure : uint32_t {
    Audio = 1, UploadQueue = 2, WakeQueue = 4, Backend = 8, Session = 16,
    Display = 32, Camera = 64, Controls = 128, Usb = 256, Storage = 512,
    Sd = 1024, Rgb = 2048, Vision = 4096
  };
  void fail(Failure f) { failures.fetch_or(f); }
  const char *voice_stall(uint64_t at) const {
    if (capture.late(at, 2000)) return "capture_stall";
    if (processing.late(at, 2000)) return "processing_stall";
    if (playback.late(at, 3000)) return "playback_stall";
    // A sender iteration may include two control writes and one audio
    // write, each bounded to 2500 ms.
    if (sender.late(at, 9000)) return "sender_stall";
    if (live_rx.late(at, 45000)) return "live_rx_stall";
    return nullptr;
  }
};
