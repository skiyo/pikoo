// SPDX-License-Identifier: Apache-2.0
#pragma once
// Each HTTP worker exclusively owns one client. No transport or pool lock is
// held while waiting on the network. Audio and Live have higher priority.
std::atomic<bool> backend_http{false};
using Governor = pikoo::ResourceGovernor;
Governor governor;
std::atomic<bool> drop_idle_http{false};
pikoo::ResourceSnapshot available_resources() {
  constexpr auto caps = MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL;
  constexpr auto dma = MALLOC_CAP_DMA | caps;
  using namespace pikoo::runtime;
  return {uint32_t(heap_caps_get_free_size(caps)),
          uint32_t(heap_caps_get_largest_free_block(caps)),
          uint32_t(heap_caps_get_free_size(dma)),
          uint32_t(heap_caps_get_largest_free_block(dma)),
          uint32_t(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
          audio_ms.load(), upload_queue ? uint32_t(uxQueueMessagesWaiting(upload_queue)) : 0u,
          upload_slots, session_us.last.load() / 1000u, bool(audio_active.load())};
}
bool acquire_http(Governor::Client kind, uint64_t deadline,
                  const std::atomic<uint64_t> &token, uint64_t expected,
                  pikoo::HttpClient &client) {
  bool deferred = false;
  while (now() < deadline && token == expected) {
    bool preparing = false, pending = false;
#if PIKOO_HAS_CAMERA
    preparing = round_policy.phase() == RoundPhase::Connecting;
#endif
    const auto s = available_resources();
    // Give cold Live first use of its stack before the second TLS client.
    if ((!preparing || active) && governor.acquire(kind, s, preparing, pending)) {
      backend_http = true;
      return true;
    }
    if (!deferred) {
      ++pikoo::runtime::deferred;
      deferred = true;
      client.close();
    }
    if (kind == Governor::Summary) break;
    vTaskDelay(pdMS_TO_TICKS(20));
  }
  return false;
}
