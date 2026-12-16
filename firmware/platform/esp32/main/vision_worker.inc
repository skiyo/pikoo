// SPDX-License-Identifier: Apache-2.0
// Each HTTP worker exclusively owns one client. No transport or pool lock is
// held while waiting on the network. Audio and Live have higher priority.
std::atomic<bool> backend_http{false};
#if PIKOO_HAS_CAMERA
std::mutex admission_mutex;
std::atomic<bool> drop_idle_http{false};
using pikoo::camera_companion::Resources;
Resources available_resources() {
  constexpr auto caps = MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL;
  return {uint32_t(heap_caps_get_free_size(caps)),
          uint32_t(heap_caps_get_largest_free_block(caps)),
          uint32_t(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
          upload_queue ? uint32_t(uxQueueMessagesWaiting(upload_queue)) : 0u,
          upload_slots};
}

bool acquire_http(bool vision, uint64_t deadline,
                  const std::atomic<uint64_t> &token, uint64_t expected,
                  pikoo::HttpClient &client) {
  bool deferred = false;
  while (now() < deadline && token == expected) {
    {
      std::lock_guard<std::mutex> lock(admission_mutex);
      // During a cold start, the Live handshake may not have allocated its
      // TLS buffers yet. Reserve headroom until that handshake settles.
      const bool parallel = vision
          ? backend_http || round_policy.phase() == RoundPhase::Connecting
          : vision_busy || vision_token != 0;
      if ((!vision && !parallel) || available_resources().admit(parallel)) {
        (vision ? vision_busy : backend_http) = true;
        return true;
      }
    }
    if (!deferred) {
      ++vision_deferred;
      deferred = true;
      if (vision) {
        const auto room = available_resources();
        history.note(now(), "vision_ram", room.internal);
        history.note(now(), "vision_block", room.largest);
        drop_idle_http = true;
        if (backend_handle) xTaskNotifyGive(backend_handle);
      }
      else client.close();
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
  return false;
}

void vision_task(void *) {
  pikoo::HttpClient client;
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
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
    if (acquire_http(true, job.deadline, vision_token, id, client)) {
      const auto admitted = now();
      history.note(admitted, "vision_queue_ms", int(admitted - job.queued_at));
      {
        std::lock_guard<std::mutex> lock(vision_mutex);
        if (vision_token == id) vision_stage = VisionStage::Encoding;
      }
      auto request = pikoo::vision_request(agent_config, id, job.deadline, result.question);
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
      vision_busy = false;
    }
    result.elapsed_ms = uint32_t(now() - job.confirmed_at);
    std::lock_guard<std::mutex> lock(vision_mutex);
    if (vision_token == id)
      vision_completed = std::move(result);
    else
      ++vision_stale;
  }
}
#endif
