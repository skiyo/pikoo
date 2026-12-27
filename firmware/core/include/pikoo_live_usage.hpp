// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>

namespace pikoo::live_media {

// A single Peer pump publishes the service's cumulative snapshots. Do not
// add repeated updates, extrapolate from uptime or treat close as usage.
class LiveUsage {
 public:
  struct Snapshot { bool available, final; unsigned ms; };
  void reset() { raw_=0; }
  void receive(double seconds,bool closed) {
    if ((raw_&Final) || !std::isfinite(seconds) || seconds<0 ||
        seconds>double(Final-2)/1000) return;
    const auto ms=uint32_t(seconds*1000+0.5);
    raw_=(ms+1) | (closed ? Final : 0);
  }
  Snapshot snapshot() const {
    const uint32_t word=raw_.load();
    return {word!=0,bool(word&Final),word ? (word&~Final)-1 : 0};
  }
 private:
  static constexpr uint32_t Final=1u<<31;
  std::atomic<uint32_t> raw_{};
};

// All timings start at the transport request except handshake and close.
// Report missing milestones explicitly. A control receipt and the first
// non-silent downlink packet say nothing about actual speaker playback.
struct LiveStages {
  LiveUsage usage;
  std::atomic<unsigned> ticket_ms{}, handshake_ms{}, ready_ms{}, first_audio_ms{}, first_voice_ms{};
  std::atomic<unsigned> close_ms{}, close_ack{};
  void reset() {
    usage.reset();
    ticket_ms=handshake_ms=ready_ms=first_audio_ms=first_voice_ms=0;
    close_ms=close_ack=0;
  }
};
} // namespace pikoo::live_media
