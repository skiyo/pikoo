// SPDX-License-Identifier: Apache-2.0
// Bounded control and epoch-checked audio transmission.

[[maybe_unused]] void sender_task(void *) {
  pikoo::LiveUpload24k upsample;
  std::string packet;
  packet.reserve(2700);
  uint32_t resample_epoch = UINT32_MAX;
  std::vector<int16_t> upsampled(
      agent_config.audio_rate == 24000 ? upload_samples * 3 / 2 : 0);
#if PIKOO_CAMERA_COMPANION
  const auto silent_audio = [&] {
    const std::array<int16_t, upload_samples * 3 / 2> silence{};
    std::string message;
    pikoo::pcm_packet(message, {}, silence.data(), agent_config.audio_rate * 40 / 1000);
    return message;
  }();
  uint64_t next_silence = 0;
#endif
  while (true) {
    health.sender.beat(now());
#if PIKOO_CAMERA_COMPANION
    if (close_on_sender) {
      PowerManager::Lease lease(power,PowerManager::Network);
      release_socket();
#if PIKOO_LIVE_VIDEO
      rtc_enabled=false;
#endif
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
#if PIKOO_LIVE_VIDEO
      if (rtc_enabled) {
        if (message.start && rtc_valid(message.connection)) run_call(std::move(message));
        break;
      }
#endif
      send_wire(message.json, message.connection, UINT32_MAX, 0, false,
                message.greeting, message.start, message.observation,
                message.selection);
    }
#if PIKOO_CAMERA_COMPANION
#if PIKOO_LIVE_VIDEO
    if (rtc_enabled) {
      if (!close_on_sender) park(health.sender,pdMS_TO_TICKS(20));
      continue;
    }
#endif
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
      char id[80];
      const int len = snprintf(id, sizeof(id), "%s-%08lx-%lu", device_id.c_str(),
                               static_cast<unsigned long>(boot_id),
                               static_cast<unsigned long>(++serial));
      if (len <= 0 || size_t(len) >= sizeof(id) ||
          !pikoo::pcm_packet(packet, id, pcm, samples)) {
        fail_queue(4);
        continue;
      }
      send_wire(packet, connection, u.epoch, u.count);
      mbedtls_platform_zeroize(packet.data(), packet.size());
      packet.clear();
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
