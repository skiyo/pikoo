// SPDX-License-Identifier: Apache-2.0
// HTTP worker owns transport buffers. The session task alone advances the Agent.

void cancel_backend() {
  // Cancelling unexecuted inference does not undo an already applied pose.
  backend.cancel();
  backend_token = backend.token();
  backend_scope = backend.scope();
  std::lock_guard<std::mutex> lock(backend_mutex);
  backend_requests.clear();
  backend_results.clear();
}
void enqueue_backend(const std::string &id, const std::string &history,
                     uint64_t at) {
  ESP_LOGI("body_trace", "delegation dispatched context_bytes=%u",
           unsigned(history.size()));
  if (!backend_handle) {
    agent.result(id, "Reasoning service unavailable. No action was taken.");
    return;
  }
  backend.start(id, history, at);
}
void backend_task(void *) {
  while (true) {
    pikoo::HttpRequest request;
    bool have = false;
#if PIKOO_HAS_CAMERA
    VisionTicket ticket;
#endif
    {
      std::lock_guard<std::mutex> lock(backend_mutex);
#if PIKOO_HAS_CAMERA
      if (vision_pending) {
        ticket = vision_pending->ticket;
        request = std::move(vision_pending->http);
        vision_pending.reset();
        have = true;
      } else
#endif
      if (!backend_requests.empty()) {
        request = std::move(backend_requests.front());
        backend_requests.pop_front();
        have = true;
      }
    }
    if (have) {
#if PIKOO_HAS_CAMERA
      if (!request.retry_transport) {
        auto result = pikoo::service_request(request, agent_config.network,
                                             vision_token, vision_scope);
        mbedtls_platform_zeroize(request.authorization.data(),
                                 request.authorization.size());
        mbedtls_platform_zeroize(request.body.data(), request.body.size());
        std::lock_guard<std::mutex> lock(backend_mutex);
        if (vision_token == result.token)
          vision_completed = VisionResult{ticket, std::move(result)};
        continue;
      }
#endif
      const auto started = now();
      auto result = pikoo::service_request(request, agent_config.network,
                                           backend_token, backend_scope);
      ESP_LOGI("pikoo",
               "backend http_status=%d duration_ms=%llu internal_min=%u "
               "largest=%u cancelled=%d",
               result.status, (unsigned long long)(now() - started),
               unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)),
               unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)),
               int(backend_token != request.token));
      mbedtls_platform_zeroize(request.authorization.data(),
                               request.authorization.size());
      std::lock_guard<std::mutex> lock(backend_mutex);
      if (backend_results.size() < 2)
        backend_results.push_back(std::move(result));
    } else {
      pikoo::service_request_idle(backend_scope);
      vTaskDelay(pdMS_TO_TICKS(10));
    }
  }
}
