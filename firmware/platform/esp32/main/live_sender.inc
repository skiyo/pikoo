// SPDX-License-Identifier: Apache-2.0
// Bounded control and epoch-checked audio transmission.

[[maybe_unused]] void sender_task(void *) {
  pikoo::LiveUpload24k upsample;
  uint32_t resample_epoch = UINT32_MAX;
  std::vector<int16_t> upsampled(
      agent_config.audio_rate == 24000 ? upload_samples * 3 / 2 : 0);
#if PIKOO_CAMERA_COMPANION
  const auto silent_audio = [&] {
    const std::array<int16_t, upload_samples * 3 / 2> silence{};
    auto message = pikoo::object();
    cJSON_AddStringToObject(message.get(), "type", "session.input_audio.append");
    const auto pcm = encode(silence.data(),
                            (agent_config.audio_rate * 40 / 1000) * sizeof(int16_t));
    cJSON_AddStringToObject(message.get(), "audio", pcm.c_str());
    return pikoo::json(message.get());
  }();
  uint64_t next_silence = 0;
#endif
  while (true) {
    health.sender.beat(now());
#if PIKOO_CAMERA_COMPANION
    if (close_on_sender) {
      PowerManager::Lease lease(power,PowerManager::Network);
      release_socket();
      close_on_sender = false;
      signal_session();
      continue;
    }
#if PIKOO_HAS_WIFI
    if (radio_stop.exchange(false)) {
      PowerManager::Lease lease(power, PowerManager::Network);
      // The policy function rechecks round_network under wifi_policy_mutex.
      if (!round_network) apply_wifi();
      signal_session();
      continue;
    }
#endif
#endif
    // Explicit USB-only fault injection. Never enabled by normal interaction.
    if (tx_hold_requested.exchange(false) && tx_enabled) {
      ++tx_holds;
      ESP_LOGI("diag", "controlled TX hold begin ms=1500");
      vTaskDelay(pdMS_TO_TICKS(1500));
      ESP_LOGI("diag", "controlled TX hold end");
    }
    // Control/cancel/heartbeat events precede the next microphone packet.
    for (int i = 0; i < 2; ++i) {
      ControlMessage message;
      {
        std::lock_guard<std::mutex> lock(tx_mutex);
        if (control_queue.empty())
          break;
        message = std::move(control_queue.front());
        control_queue.pop_front();
      }
      send_wire(message.json, message.connection, UINT32_MAX, 0, false,
                message.greeting, message.start, message.observation,
                message.selection);
    }
#if PIKOO_CAMERA_COMPANION
    if (narration != Narration::None && !uploading && now() >= next_silence) {
      if (send_wire(silent_audio, connection_epoch.load(), UINT32_MAX, 0, true)) {
#if PIKOO_HAS_CAMERA
        if (narration == Narration::Photo || narration == Narration::WaitingPhoto)
          ++photo_silence_frames;
#endif
      }
      next_silence = now() + 40;
    }
#endif
    Upload u;
    if (tx_enabled && uploading &&
        xQueueReceive(upload_queue, &u, 0) == pdTRUE &&
        u.epoch == stream_epoch) {
      const auto connection = connection_epoch.load();
      auto o = event("session.input_audio.append");
      const int16_t *pcm = u.pcm;
      size_t samples = u.count;
      if (agent_config.audio_rate == 24000) {
        if (resample_epoch != u.epoch) {
          upsample.reset();
          resample_epoch = u.epoch;
        }
        samples = upsample.convert(u.pcm, u.count, upsampled.data());
        if (!samples) {
          fail_queue(4);
          continue;
        }
        pcm = upsampled.data();
      }
      auto audio = encode(pcm, samples * 2);
      cJSON_AddStringToObject(o, "audio", audio.c_str());
      send_wire(stringify(o), connection, u.epoch, u.count);
    }
    bool control_pending;
    {
      std::lock_guard<std::mutex> lock(tx_mutex);
      control_pending = !control_queue.empty();
    }
    if (control_pending || (uploading && tx_enabled && uxQueueMessagesWaiting(upload_queue)))
      continue;
    TickType_t wait = portMAX_DELAY;
#if PIKOO_CAMERA_COMPANION
    // Silent preconnection and narration still need a 40 ms clock.
    if (tx_enabled && !uploading) wait = pdMS_TO_TICKS(40);
#endif
    park(health.sender, wait);
  }
}
