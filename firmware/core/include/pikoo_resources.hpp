// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <atomic>
#include <cstdint>
namespace pikoo {
struct ResourceSnapshot {
  uint32_t internal_free, internal_largest, dma_free, dma_largest, psram_free;
  uint32_t audio_buffer_ms, microphone_queue_depth, microphone_slots, session_delay_ms;
  bool audio_active;
  bool background_ok() const {
    return (!audio_active || audio_buffer_ms >= 250) &&
           (!microphone_slots || microphone_queue_depth * 4 < microphone_slots) &&
           session_delay_ms <= 20;
  }
};

// Reserve before allocating. Atomic bits cover the interval in which a second
// TLS request cannot yet see the first handshake's allocations in heap stats.
class ResourceGovernor {
public:
  enum Client : unsigned { Live = 1, Vision = 2, Backend = 4, Summary = 8 };
  bool acquire(Client client, ResourceSnapshot s, bool live_pending = false,
               bool vision_pending = false) {
    const unsigned mine = static_cast<unsigned>(client);
    unsigned mask = occupied_.load();
    for (;;) {
      if (mask & mine) return false;
      const bool parallel = mask || (live_pending && client != Live);
      const bool background = client == Summary;
      if ((background && (parallel || vision_pending || !s.background_ok())) ||
          (client == Backend && vision_pending && !(mask & Vision)) ||
          (client != Live && !s.background_ok()) ||
          s.internal_free < (parallel ? 48u : 24u) * 1024 ||
          s.internal_largest < (parallel ? 12u : 6u) * 1024 ||
          s.dma_free < (parallel ? 16u : 8u) * 1024 ||
          s.dma_largest < 4096 || s.psram_free < (parallel ? 768u : 384u) * 1024 ||
          (mask && (mask & (mask - 1)))) {
        ++denied;
        return false;
      }
      if (occupied_.compare_exchange_weak(mask, mask | mine)) return true;
    }
  }
  void release(Client c) { occupied_.fetch_and(~unsigned(c)); }
  unsigned active() const { return occupied_.load(); }
  std::atomic<uint32_t> denied{0};
private:
  std::atomic<unsigned> occupied_{0};
};
} // namespace pikoo
