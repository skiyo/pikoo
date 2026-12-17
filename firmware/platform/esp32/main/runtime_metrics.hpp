// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <atomic>
#include <cstdint>
namespace pikoo::runtime {
struct Duration {
  std::atomic<uint32_t> last{0}, peak{0}, calls{0};
  void record(uint32_t value) {
    last = value;
    ++calls;
    auto old = peak.load();
    while (old < value && !peak.compare_exchange_weak(old, value)) {}
  }
};
inline Duration session_us, storage_us, read_us, write_us, decode_us, frame_us;
inline std::atomic<uint32_t> pending{0}, failed{0}, deferred{0}, local_gaps{0},
    supply_gaps{0}, audio_ms{0}, audio_active{0}, key_us{0}, alloc_errors{0},
    vision_ms{0}, vision_audio_ms{0}, drafts{0};
struct Network {
  Duration dns, tcp, proxy_tls, tunnel, service_tls, send, first_byte, parse;
};
inline Network live_net, image_net, backend_net;
} // namespace pikoo::runtime
