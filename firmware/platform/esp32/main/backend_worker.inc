// SPDX-License-Identifier: Apache-2.0
// HTTP worker owns transport buffers. The session task alone advances the
// Agent.

// The same HTTP worker serves foreground work first. Only the session task
// moves a returned summary into FamilyStore, after a generation check.
void cancel_summary() {
  auto old = summary_token.exchange(0);
  if (!old)
    return;
  summary_scope = 0;
  std::lock_guard<std::mutex> lock(backend_mutex);
  summary_pending.reset();
  summary_completed.reset();
  agent.memory.cancel(old);
}
void memory_tick(uint64_t at) {
  auto token = summary_token.load();
  if (token && (!active || muted || !network_ready() || backend.busy() ||
                !agent.memory.active(token))) {
    cancel_summary();
    return;
  }
  if (token) {
    std::optional<pikoo::HttpResult> complete;
    {
      std::lock_guard<std::mutex> lock(backend_mutex);
      complete.swap(summary_completed);
    }
    if (complete) {
      agent.memory.complete(complete->token, pikoo::summary_answer(*complete));
      summary_scope = 0;
      summary_token = 0;
    }
    return;
  }
  if (!family_ready || !active || !voice_connected || muted || !uploading ||
      !available_resources().background_ok() || !network_ready() || !backend_handle || agent_config.llm.url.empty() ||
      backend.busy() || agent.working() || agent.recent_input(at))
    return;
  std::string evidence;
  if (!agent.memory.take(evidence, token))
    return;
  auto request = pikoo::summary_request(agent_config, token, evidence, at);
  if (!request.token) {
    agent.memory.abandon();
    return;
  }
  std::lock_guard<std::mutex> lock(backend_mutex);
  summary_token = token;
  summary_scope = request.scope;
  summary_pending = std::move(request);
  xTaskNotifyGive(backend_handle);
}
void observe_playback(uint64_t at, bool closing = false) {
  if (!family_ready || !active || muted || net_down || overflow)
    return;
  size_t pending;
  uint32_t epoch;
  {
    std::lock_guard<std::mutex> lock(play_mutex);
    epoch = playback.epoch();
    pending = playback.in_flight();
  }
  agent.memory.played(epoch, pending, at, closing);
}
void cancel_backend() {
  cancel_summary();
  if (search_token) {
    history.note(now(), "search_cancel");
    search_token = 0;
  }
  // Cancelling unexecuted inference does not undo an already applied pose.
  backend.cancel();
  backend_token = backend.token();
  backend_scope = backend.scope();
  if (backend_handle) xTaskNotifyGive(backend_handle);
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
  pikoo::HttpClient client;
#if PIKOO_LIVE_VIDEO
  client.allow_background_setup(true);
#endif
  while (true) {
#if PIKOO_HAS_CAMERA
    if (drop_idle_http.exchange(false)) client.close();
#endif
    pikoo::HttpRequest request;
    bool have = false, summary = false;
    {
      std::lock_guard<std::mutex> lock(backend_mutex);
      if (!backend_requests.empty()) {
        request = std::move(backend_requests.front());
        backend_requests.pop_front();
        have = true;
      } else if (summary_pending) {
        request = std::move(*summary_pending);
        summary_pending.reset();
        summary = have = true;
      }
    }
    if (have) {
      PowerManager::Lease lease(power, PowerManager::Backend);
      if (summary) {
        pikoo::HttpResult result{request.token, 0, {}};
        if (acquire_http(Governor::Summary, request.deadline, summary_token, request.token, client)) {
          result = client.request(request, agent_config.network, summary_token, summary_scope);
          governor.release(Governor::Summary);
          backend_http = false;
        }
        mbedtls_platform_zeroize(request.authorization.data(),
                                 request.authorization.size());
        mbedtls_platform_zeroize(request.body.data(), request.body.size());
        std::lock_guard<std::mutex> lock(backend_mutex);
        if (summary_token == result.token)
          summary_completed = std::move(result);
        continue;
      }
      if (!acquire_http(Governor::Backend, request.deadline, backend_token, request.token, client)) {
        mbedtls_platform_zeroize(request.authorization.data(), request.authorization.size());
        std::lock_guard<std::mutex> lock(backend_mutex);
        if (backend_token == request.token && backend_results.size() < 2)
          backend_results.push_back({request.token, 0, {}});
        continue;
      }
      const auto started = now();
      auto result = client.request(request, agent_config.network,
                                   backend_token, backend_scope);
      governor.release(Governor::Backend);
      backend_http = false;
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
      client.idle(backend_scope);
      if (!backend_scope) client.close();
      ulTaskNotifyTake(pdTRUE, backend_scope ? pdMS_TO_TICKS(1000) : portMAX_DELAY);
    }
  }
}
