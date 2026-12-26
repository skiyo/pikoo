// SPDX-License-Identifier: Apache-2.0
// Device identity and staged audio worker startup.

void initialize_device_id() {
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  char id[48];
  snprintf(id, sizeof(id), "pikoo-%02x%02x%02x%02x%02x%02x", mac[0], mac[1],
           mac[2], mac[3], mac[4], mac[5]);
  device_id = id;
}
#if PIKOO_HAS_AUDIO
void start_audio() {
  if (board::audio_init(false) != ESP_OK)
    return;
  auto afe_config =
      afe_config_init("MR", nullptr, AFE_TYPE_FD, AFE_MODE_LOW_COST);
  if (!afe_config)
    return;
  afe_config->wakenet_init = false;
  afe_config->vad_model_name = nullptr;
  afe_config->vad_init = true;
  afe_config->aec_init = true;
  afe_config->aec_mode = AEC_MODE_FD_LOW_COST;
#if PIKOO_LIVE_VIDEO
  afe_config->aec_filter_length = 2;
  afe_config->aec_nlp_level = AEC_NLP_LEVEL_NORMAL;
#endif
  afe_config->vad_mute_playback = false;
  // FD already performs nonlinear echo suppression. An additional WebRTC NS
  // stage is discouraged by ESP-SR's config check for recognition input.
  afe_config->ns_init = false;
  afe_config->afe_ns_mode = AFE_NS_MODE_WEBRTC;
  afe_config->memory_alloc_mode = AFE_MEMORY_ALLOC_MORE_PSRAM;
  afe_config->afe_perferred_core = 0;
  afe_config->afe_perferred_priority = 7;
  ESP_LOGI("pikoo", "AEC type=%d mode=%d filter=%d nlp=%d",
           int(afe_config->afe_type), int(afe_config->aec_mode),
           afe_config->aec_filter_length, int(afe_config->aec_nlp_level));
  afe = esp_afe_handle_from_config(afe_config);
  afe_data = afe ? afe->create_from_config(afe_config) : nullptr;
  afe_config_free(afe_config);
  if (!afe_data || afe->get_feed_chunksize(afe_data) <= 0 ||
      afe->get_feed_chunksize(afe_data) > 512 || afe->get_feed_channel_num(afe_data) != 2)
    return;
  ESP_LOGI("pikoo", "AFE feed=%d fetch=%d channels=%d",
           afe->get_feed_chunksize(afe_data),
           afe->get_fetch_chunksize(afe_data),
           afe->get_feed_channel_num(afe_data));
  // Allocate the core workers before optional models or displays.
  // All workers wait at a startup barrier until every handle is valid.
  const auto launch = [](TaskFunction_t run, const char *name, uint32_t stack,
                         int priority, TaskHandle_t *handle, int core) {
#if PIKOO_LIVE_VIDEO
    if (run==sender_task)
      return xTaskCreatePinnedToCoreWithCaps([](void *arg) {
        ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        reinterpret_cast<TaskFunction_t>(arg)(nullptr);
      },name,24576,reinterpret_cast<void *>(run),priority,handle,1,
         MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)==pdPASS;
#endif
    return xTaskCreatePinnedToCore([](void *arg) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      reinterpret_cast<TaskFunction_t>(arg)(nullptr);
    }, name, stack, reinterpret_cast<void *>(run), priority, handle, core) == pdPASS;
  };
  constexpr auto capture_stack = PIKOO_CAMERA_COMPANION ? 6144 : 8192;
  constexpr auto processing_stack = PIKOO_CAMERA_COMPANION ? 10240 : 12288;
  if (!launch(capture_task, "capture", capture_stack, 8, &capture_handle, 0) ||
      !launch(processing_task, "audio-process", processing_stack, 6, &process_handle, 1) ||
      !launch(playback_task, "playback", 8192, 6, &playback_handle, 1) ||
      !launch(sender_task, "sender", 8192, 5, &sender_handle, 1)) {
    for (auto h : {capture_handle, process_handle, playback_handle, sender_handle})
      if (h) {
#if PIKOO_LIVE_VIDEO
        if (h==sender_handle) vTaskDeleteWithCaps(h);
        else
#endif
          vTaskDelete(h);
      }
    capture_handle = process_handle = playback_handle = sender_handle = nullptr;
    return;
  }
  wake_ready = PIKOO_HAS_WAKE && wake_enabled && wake_queue && wake_init();
  if (PIKOO_HAS_WAKE && wake_enabled && !wake_ready)
    history.note(now(), "wake_unavailable");
  audio_ready = true;
  if (!sync_capture()) history.note(now(), "microphone_init");
  for (auto h : {capture_handle, process_handle, playback_handle, sender_handle})
    xTaskNotifyGive(h);
}
#endif
