// SPDX-License-Identifier: Apache-2.0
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
