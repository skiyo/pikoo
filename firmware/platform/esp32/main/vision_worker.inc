// SPDX-License-Identifier: Apache-2.0
// Each HTTP worker exclusively owns one client. No transport or pool lock is
// held while waiting on the network. Audio and Live have higher priority.
std::atomic<bool> backend_http{false};
using Governor = pikoo::ResourceGovernor;
Governor governor;
std::atomic<bool> drop_idle_http{false}, drop_idle_vision{false};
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
    pending = vision_token != 0;
#endif
    const auto s = available_resources();
    // Give cold Live first use of its stack before the second TLS client.
    if ((!preparing || active) && governor.acquire(kind, s, preparing, pending)) {
#if PIKOO_HAS_CAMERA
      if (kind == Governor::Vision) vision_busy = true;
      else
#endif
        backend_http = true;
      return true;
    }
    if (!deferred) {
      ++pikoo::runtime::deferred;
      deferred = true;
      client.close();
#if PIKOO_HAS_CAMERA
      ++vision_deferred;
      if (kind != Governor::Vision) {
        drop_idle_vision=true;
        if (vision_handle) xTaskNotifyGive(vision_handle);
      } else {
        history.note(now(), "vision_ram", s.internal_free);
        history.note(now(), "vision_block", s.internal_largest);
        drop_idle_http = true;
        if (backend_handle) xTaskNotifyGive(backend_handle);
      }
#endif
    }
    if (kind == Governor::Summary) break;
    vTaskDelay(pdMS_TO_TICKS(20));
  }
  return false;
}

#if PIKOO_HAS_CAMERA
void vision_task(void *) {
  pikoo::HttpClient client;
  client.allow_image_reuse(true);
  for (;;) {
    ulTaskNotifyTake(pdTRUE, client.connected() ? pdMS_TO_TICKS(15000) : portMAX_DELAY);
    if (drop_idle_vision.exchange(false) || !network_ready()) client.close();
    else client.idle(vision_scope);
    VisionRequest job;
    {
      std::lock_guard<std::mutex> lock(vision_mutex);
      if (!vision_pending) continue;
      job = std::move(*vision_pending);
      vision_pending.reset();
    }
    PowerManager::Lease lease(power, PowerManager::Vision);
    auto &result = job.result;
    const auto id = result.request_id;
    if (acquire_http(Governor::Vision, job.deadline, vision_token, id, client)) {
      const auto admitted = now();
      history.note(admitted, "vision_queue_ms", int(admitted - job.queued_at));
      {
        std::lock_guard<std::mutex> lock(vision_mutex);
        if (vision_token == id) vision_stage = VisionStage::Encoding;
      }
      auto request = pikoo::vision_request(agent_config, id, job.deadline, result.question);
      request.scope=vision_scope.load();
      if (request.token && job.image && vision_token == id) {
        auto reply = client.request(request, agent_config.network, vision_token,
            vision_scope, {job.image->jpeg.get(), job.image->bytes},
            [](uint64_t token, uint8_t percent) {
              {
                std::lock_guard<std::mutex> lock(vision_mutex);
                if (vision_token != token) return;
                vision_percent = percent;
                vision_stage = percent == 100 ? VisionStage::WaitingResult
                                              : VisionStage::Uploading;
              }
              // Wake the panel for transitions only. It samples the current
              // percentage on its animation tick, never for every TCP write.
              if (percent == 0 || percent == 100) {
                history.note(now(), percent ? "vision_uploaded" : "vision_uploading");
                signal_display();
              }
            });
        result.http_status = reply.status;
        if (vision_token == id)
          pikoo::decode_vision(reply, result);
        mbedtls_platform_zeroize(reply.body.data(), reply.body.size());
      }
      mbedtls_platform_zeroize(request.authorization.data(), request.authorization.size());
      mbedtls_platform_zeroize(request.body.data(), request.body.size());
      governor.release(Governor::Vision);
      vision_busy = false;
    }
    result.elapsed_ms = uint32_t(now() - job.confirmed_at);
    client.idle(vision_scope);
    std::lock_guard<std::mutex> lock(vision_mutex);
    if (vision_token == id)
      vision_completed = std::move(result);
    else
      ++vision_stale;
  }
}
#endif
