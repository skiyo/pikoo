// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
namespace pikoo::runtime {
inline std::atomic<bool> maintenance_allowed{false};
struct Duration {
  std::atomic<uint32_t> last{0}, peak{0}, calls{0};
  void record(uint32_t value) {
    last = value;
    ++calls;
    auto old = peak.load();
    while (old < value && !peak.compare_exchange_weak(old, value)) {}
  }
};
// Single producer per window. Percentiles are sampled on USB only.
// A concurrent reader may see one newer observation at wraparound.
struct Window : Duration {
  using Samples = std::array<std::atomic<uint32_t>, 128>;
#ifdef ESP_PLATFORM
  explicit Window(Samples &bins) : values(bins) {}
  Samples &values;
#else
  Samples values{};
#endif
  void record(uint32_t value) {
    values[calls.load()%values.size()].store(value);
    Duration::record(value);
  }
  uint32_t p99() const { return percentile(99); }
  uint32_t percentile(unsigned p) const {
    std::array<uint32_t,128> tmp{};
    const auto n=std::min<size_t>(tmp.size(),calls.load());
    if (!n) return 0;
    for (size_t i=0;i<n;++i) tmp[i]=values[i].load();
    auto rank=(n*std::clamp(p,1u,100u)-1)/100;
    std::nth_element(tmp.begin(),tmp.begin()+rank,tmp.begin()+n);
    return tmp[rank];
  }
};
#ifdef ESP_PLATFORM
extern Window session_us, key_dispatch_us, key_stop_us;
#else
inline Window session_us, key_dispatch_us, key_stop_us;
#endif
inline std::atomic<uint64_t> drain_at{0};
inline std::atomic<uint32_t> drain_failure{0}, drain_retries{0}, storage_progress{0};
inline Duration storage_us, read_us, write_us, decode_us, frame_us;
inline Duration narration_refill_us;
inline Duration button_read_us;
inline std::atomic<uint32_t> button_read_failures{0};
inline std::atomic<uint32_t> touch_read_failures{0}, touch_deferred{0};
inline std::atomic<uint32_t> touch_bus_busy{0}, touch_deadlines{0};
inline std::atomic<uint32_t> touch_last_code{0}, touch_last_phase{0};
inline Duration touch_us;
inline std::atomic<uint32_t> bus_wait_timeouts{0}, bus_driver_timeouts{0};
// A drained narration and the next chat can share one Live stream ID.
// Only the first new block after a confirmed drain is a fresh prefill.
enum class AudioGap { None, Refill, Local, Supply };
inline AudioGap audio_gap(uint64_t us, bool after_narration, bool restarted,
                          bool inside_chunk, bool buffered) {
  if (us <= 45000) return AudioGap::None;
  if (after_narration && restarted && !inside_chunk) return AudioGap::Refill;
  return inside_chunk || (buffered && !restarted) ? AudioGap::Local : AudioGap::Supply;
}
inline std::atomic<void *> sqlite_task{nullptr};
inline std::atomic<uint32_t> decode_errors{0}, retries{0};

inline std::atomic<uint32_t> pending{0}, failed{0}, deferred{0}, local_gaps{0},
    supply_gaps{0}, audio_ms{0}, audio_active{0}, alloc_errors{0},
    vision_ms{0}, vision_audio_ms{0}, drafts{0};
struct Network {
  Duration dns, tcp, proxy_tls, tunnel, service_tls, send, first_byte, parse;
  std::atomic<uint32_t> reused{0}, status{0}, errors{0};
  std::atomic<uint32_t> attempts{0}, retries{0}, elapsed_ms{0};
  std::atomic<int> fault_code{0};
  std::atomic<const char *> stage{"idle"}, last_fault{"none"};
  std::atomic<bool> proxied{false};
  void begin(bool proxy = false) {
    // One worker per lane. A failed handshake has no response latency,
    // even if a previous request on this lane received a response.
    proxied = proxy;
    stage = "connect";
    status = elapsed_ms = 0;
    for (auto d : {&dns,&tcp,&proxy_tls,&tunnel,&service_tls,&send,&first_byte,&parse}) {
      d->calls = 0;
      d->last = 0;
    }
    ++attempts;
  }
  void failed(const char *label, int code) {
    last_fault = label;
    fault_code = code;
    ++errors;
  }
};
inline Network live_net, image_net, backend_net, ticket_net, search_net;
} // namespace pikoo::runtime
