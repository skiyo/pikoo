// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <algorithm>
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
// Only the session task owns the probe. Flash commits can preempt a
// PSRAM-backed display task in the middle of a frame. Give it a chance to
// complete a strip before latching a permanent fault. A wedged DMA transfer
// still has the much shorter, independent timeout in the panel driver.
class DisplayWatch {
public:
  enum State { Current, Probe, Waiting, Stalled, Recovered };
  State check(const TaskPulse &pulse, uint64_t ms, bool contention) {
    if (!pulse.late(ms, 2500)) {
      const bool recovered = probing_;
      probing_ = false;
      return recovered ? Recovered : Current;
    }
    if (!probing_) {
      probing_ = true;
      retry_at_ = ms + 500;
      return Probe;
    }
    if (pulse.late(ms, 8000)) return Stalled;
    if (contention) retry_at_ = ms + 500;
    return ms >= retry_at_ ? Stalled : Waiting;
  }
private:
  bool probing_ = false;
  uint64_t retry_at_ = 0;
};

// Only the renderer may leave quarantine. A watchdog or a new call requests a
// probe, but can never release an in-flight DMA strip or create a second task.
struct PanelRecovery {
  enum Phase { Running, Sleeping, Waiting, Dma, Requested, Recovering, Restored, Fault };
  std::atomic<Phase> state{Running};
  std::atomic<bool> tried{false}, reopen{false};
  bool request(bool manual=false) {
    if (manual) reopen=true;
    auto current=state.load();
    while (current!=Requested && current!=Recovering && current!=Restored) {
      if (tried && !manual) { state=Fault; return false; }
      if (state.compare_exchange_weak(current,Requested)) return true;
    }
    return false;
  }
  bool start() {
    Phase expected=Requested;
    if (!state.compare_exchange_strong(expected,Recovering)) return false;
    tried=true;
    return true;
  }
  void finish(bool success) { state=success ? Restored : Fault; }
  void progress(Phase next) {
    auto prior=state.load();
    while (prior<=Dma && !state.compare_exchange_weak(prior,next)) {}
  }
  bool pending() const {
    auto current=state.load();
    return current>=Requested && current<=Restored;
  }
  void frame() { tried=false; progress(Running); }
};
inline unsigned key_backoff(unsigned failures,bool engaged) {
  return std::min(engaged ? 40u : 200u, 10u << std::min(failures,5u));
}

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
