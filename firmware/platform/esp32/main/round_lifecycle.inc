// SPDX-License-Identifier: Apache-2.0
// Round-board transitions and radio policy. Only the session task changes phases.

#if PIKOO_HAS_WIFI
std::mutex wifi_policy_mutex;
void on_network_lost() {
#if PIKOO_CAMERA_COMPANION
  if (!round_network)
    return;
#if PIKOO_HAS_CAMERA
  if (camera_active) network_lost = true;
#endif
  if (!awake)
    return;
#endif
  history.finish(now(), "wifi_lost");
  gate_off();
  network_lost = true;
  net_down = true;
  board::silence();
}
void apply_wifi() {
  std::lock_guard<std::mutex> lock(wifi_policy_mutex);
  if (!agent_ready || !has_networks())
    return;
  bool enabled = wifi_enabled;
#if PIKOO_CAMERA_COMPANION
  enabled = enabled && round_network;
#endif
  if (!wifi_driver_ready && enabled)
    wifi_driver_ready =
        pikoo::wifi::configure(on_network_lost) == ESP_OK;
  if (wifi_driver_ready && pikoo::wifi::set_enabled(enabled) != ESP_OK)
    ESP_LOGW("pikoo", "Could not apply the Wi-Fi setting");
}
#endif
#if PIKOO_CAMERA_COMPANION
void set_round_network(bool enabled) {
#if PIKOO_HAS_CAMERA
  session_radio = enabled;
  enabled = enabled || vision_radio;
#endif
  enabled = enabled && !local_wake_test();
  if (enabled == round_network) return;
  round_network = enabled;
#if PIKOO_HAS_WIFI
#ifdef ESP_PLATFORM
#if PIKOO_HAS_CAMERA
  if (!enabled) {
    vision_scope=0;
    if (vision_handle) xTaskNotifyGive(vision_handle);
  }
#endif
  if (!enabled && sender_handle) {
    radio_stop = true;
    xTaskNotifyGive(sender_handle);
    return;
  }
#endif
  apply_wifi();
#endif
}

void round_standby([[maybe_unused]] bool keep_library = false) {
#if PIKOO_LIBRARY
  if (!keep_library && !album_open)
    close_library();
#endif
#if PIKOO_LIVE_VIDEO
  finish_lens();
#endif
  history.finish(now(), muted ? "muted" : "standby");
  camera_hint_until = 0;
  camera_button_feedback_until = 0;
#if PIKOO_HAS_CAMERA
  if (camera_active) photo_voice.hangup();
#endif
  request_prompt(RoundPrompt::None);
  end_socket();
  interaction.reset();
  muted ? session.mute() : session.stop();
  next_retry = 0;
  set_round_network(false);
  quiet_until = now() + 500;
  round_policy.standby();
  live_quiet_ms = live_idle_blockers = 0;
  sync_capture();
}

void round_connect(RoundPrompt prompt, uint64_t at, Wake cause = {}) {
  if (local_wake_test() || muted || stop_request || voice_exit || !audio_ready || !audio_enabled)
    return;
  if (!cause) cause = {Source::Photo, stream_epoch, at};
  camera_hint_until = 0;
  screen_sleep=false;
#if PIKOO_DRIVER_JD9853
  board::lcd147::show_demo(board::lcd147::Screen::Status);
#endif
  round_policy.connect(at, prompt);
  end_socket();
  if (local_wake_test() || muted || stop_request || voice_exit) {
    round_standby();
    return;
  }
#if PIKOO_HAS_CAMERA
  // A deliberate restart on the same result page may restore the quoted
  // text to the new session. It must never replay the image or narration.
  if ((cause.source == Source::K1 || cause.source == Source::USB) &&
      photo_flow.stage() == PhotoStage::Answer && photo_answer && photo_voice.offered) {
    photo_voice.user_start();
    photo_voice.restore_context = true;
  }
#endif
#if PIKOO_LIVE_VIDEO
  video_requested=cause.source==Source::K1 && agent_config.live.model=="gpt-live-1.2" &&
      !agent_config.network.proxy_url.empty() &&
      (agent_config.live.url=="wss://api.openai.com/v1/live/sessions" ||
       agent_config.live.url=="wss://api.openai.com/v1/live");
  if (video_requested) start_lens(at);
#endif
  history.begin(cause);
#ifdef ESP_PLATFORM
  signal_workers();
#endif
  close_code = 0;
  interaction.reset();
  session.stop();
  session.state = State::Connecting;
  request_prompt(audio_ready && audio_enabled ? prompt : RoundPrompt::None);
#if PIKOO_HAS_SD
  check_media();
#endif
  set_round_network(!muted && audio_enabled && !agent_config.live.url.empty());
}

void round_offline(uint64_t at) {
#if PIKOO_LIVE_VIDEO
  finish_lens();
#endif
#if PIKOO_HAS_CAMERA
  if (camera_active) photo_voice.hangup();
#endif
  history.finish(at, !audio_ready ? "audio_unavailable" :
                 !agent_ready ? "config_unavailable" :
                 !network_ready() ? "wifi_unavailable" :
                 time(nullptr) < 1700000000 ? "clock_timeout" :
                 !voice_connected ? round_policy.connect_failure() :
                 round_policy.phase() == RoundPhase::Connected ?
                    (prompt_pending() ? "cue_timeout" : "cue_failed") :
                 round_policy.phase() == RoundPhase::Greeting ?
                     (local_audio_at ? "greeting_drain_timeout" : "greeting_timeout")
                 : "offline");
  journal.fault(boot_id, int(esp_reset_reason()), history.latest());
  round_policy.offline(at);
  request_prompt(RoundPrompt::None);
  end_socket();
  set_round_network(false);
  session.stop();
  session.state = State::Offline;
  round_policy.offline(now()); // allow the full feedback interval after socket teardown
  if (!muted && audio_enabled && audio_ready && !local_wake_test())
    request_prompt(RoundPrompt::Failure);
  rgb_failure();
}

void start_narration(Narration kind, uint64_t at) {
  session.state = State::Speaking;
  const bool early = kind == Narration::Greeting && round_policy.received();
  local_audio_at = early ? at : 0;
  narration_at = at;
  history.phase(at, kind == Narration::Greeting ? "greeting" :
                kind == Narration::Farewell ? "farewell" : "photo");
  if (!early && kind != Narration::Photo) {
    greeting_control = kind == Narration::Greeting;
    // Only advertise the wake word if local detection can resume in standby.
    const bool wake_available = wake_enabled && wake_ready && audio_enabled && !muted;
    if (!agent.announce(kind == Narration::Farewell, wake_available)) {
      history.finish(at, greeting_control ? "greeting_enqueue_failed" : "farewell_enqueue_failed");
      net_down = true;
    }
    greeting_control = false;
  }
  narration = kind;
}

bool narration_drained(uint64_t at) {
  if (narration == Narration::None || !local_audio_at ||
      local_audio_at < narration_at || at < local_audio_at + 900)
    return false;
  std::lock_guard<std::mutex> lock(play_mutex);
  return !playback.in_flight() && board::speaker_level() <= .003f;
}

void round_retire(uint64_t at) {
#if PIKOO_LIVE_VIDEO
  finish_lens();
#endif
  gate_off();
  // The same Live stream ID carries the goodbye. Drop queued silence
  // without blacklisting the ID as cancellation would.
  {
    std::lock_guard<std::mutex> lock(play_mutex);
    board::silence();
    playback.reset();
  }
  round_policy.retire(at);
  start_narration(Narration::Farewell, at);
}
#endif
