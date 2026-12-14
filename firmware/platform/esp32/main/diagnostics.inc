// SPDX-License-Identifier: Apache-2.0
// Manual controls and numeric USB counters.

[[maybe_unused]] void control_action(pikoo::Button::Action action) {
#if PIKOO_CAMERA_COMPANION
#endif
  if (!config_ready)
    return;
  if (action == pikoo::Button::Double) {
    board::silence();
    gate_off();
    queue_body("body_perform", R"({"action":"sleep"})");
  } else if (action == pikoo::Button::Press) {
    auto state = visual_state.load();
    if (state == State::Speaking || state == State::Thinking) {
      board::silence();
      queue_body("body_perform", R"({"action":"stop_speaking"})");
    } else if (state == State::Idle || state == State::Offline)
      post_wake({Source::Button, stream_epoch, now()});
  } else if (action == pikoo::Button::Hold) {
    muted = !muted;
    gate_off();
    board::silence();
    if (config_ready)
      sync_capture();
    stop_request = true;
  }
}
void diagnostics() {
#if PIKOO_HAS_WIFI
  const int rssi = pikoo::wifi::rssi();
#else
  const int rssi = 0;
#endif
  ESP_LOGI(
      "diag",
      "board=%s version=%s state=%d wifi=%d muted=%d upload=%d frames=%lu "
      "reconnects=%lu heap=%u min_heap=%u internal=%u internal_min=%u "
      "largest=%u playback_peak_samples=%u upload_peak_frames=%u "
      "backend_stack_free=%u psram=%u fps=%.1f "
      "mic=%.5f ref=%.5f output=%.5f rx_errors=%lu tx_errors=%lu reset=%d "
      "uptime_ms=%llu wake_max_us=%lu wake_calls=%lu capture_stack_free=%u "
      "process_stack_free=%u mic_peak=%.5f ref_peak=%.5f received_audio=%lu "
      "captured_samples=%lu processed_samples=%lu uploaded_samples=%lu "
      "processed_level=%.5f render_us=%lu transfer_us=%lu send_us=%lu "
      "send_max_us=%lu resample_max_us=%lu receive_max_us=%lu volume_db=%d "
      "dac_reg=%d rssi=%d playback_gaps=%lu playback_gap_max_us=%lu "
      "wake_score=%.3f wake_peak=%.3f wake_raw_peak=%.3f wake_hits=%lu "
      "wake_errors=%lu wake_dropped=%lu wake_test=%d "
      "frame_tx=%lu frame_tx_errors=%lu stop_max_us=%lu upload_pending=%u "
      "session_steps=%lu tx_holds=%lu sender_stack_free=%u "
      "wake_model_sha=%s wake_policy_sha=%s",
      pikoo::hardware::Name, esp_app_get_description()->version, int(visual_state.load()),
      int(network_ready()), int(muted.load()), int(uploading.load()),
      (unsigned long)upload_count.load(), (unsigned long)reconnect_count.load(),
      unsigned(esp_get_free_heap_size()),
      unsigned(esp_get_minimum_free_heap_size()),
      unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
      unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)),
      unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)),
      unsigned(playback_peak_samples.load()),
      unsigned(upload_peak_frames.load()),
      unsigned(backend_handle ? uxTaskGetStackHighWaterMark(backend_handle)
                              : 0),
      unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
      board::display_fps(), board::microphone_level(), board::reference_level(),
      board::output_level(), (unsigned long)board::capture_errors(),
      (unsigned long)board::playback_errors(), int(esp_reset_reason()),
      (unsigned long long)now(), (unsigned long)wake_max_inference_us(),
      (unsigned long)wake_inference_count(),
      unsigned(capture_handle ? uxTaskGetStackHighWaterMark(capture_handle)
                              : 0),
      unsigned(process_handle ? uxTaskGetStackHighWaterMark(process_handle)
                              : 0),
      board::microphone_peak(), board::reference_peak(),
      (unsigned long)received_audio_count.load(),
      (unsigned long)captured_samples.load(),
      (unsigned long)processed_samples.load(),
      (unsigned long)uploaded_samples.load(), processed_level.load(),
      (unsigned long)board::display_render_us(),
      (unsigned long)board::display_transfer_us(),
      (unsigned long)send_last_us.load(), (unsigned long)send_max_us.load(),
      (unsigned long)resample_max_us.load(),
      (unsigned long)receive_max_us.load(), board::volume_db(),
      board::volume_register(), rssi, (unsigned long)playback_gaps.load(),
      (unsigned long)playback_gap_max_us.load(), wake_score(),
      wake_peak_score(), wake_raw_peak_score(),
      (unsigned long)wake_detection_count(), (unsigned long)wake_error_count(),
      (unsigned long)wake_dropped.load(), int(local_wake_test()),
      (unsigned long)pikoo::coalesced_frames(),
      (unsigned long)pikoo::frame_write_errors(),
      (unsigned long)transport_stop_max_us.load(),
      unsigned(upload_queue ? uxQueueMessagesWaiting(upload_queue) : 0),
      (unsigned long)session_steps.load(), (unsigned long)tx_holds.load(),
      unsigned(sender_handle ? uxTaskGetStackHighWaterMark(sender_handle) : 0),
      wake_model_identity(), wake_policy_identity());
}
