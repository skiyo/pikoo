// SPDX-License-Identifier: Apache-2.0
// USB protocol, physical buttons and touch. Post events to the session task.

void report_extensions() {
  auto status = pikoo::object();
  cJSON_AddNumberToObject(status.get(),"agent_version",3);
  cJSON_AddNumberToObject(status.get(), "task_failures", health.failures.load());
  constexpr uint32_t dma = MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
  cJSON_AddNumberToObject(status.get(), "dma_free", heap_caps_get_free_size(dma));
  cJSON_AddNumberToObject(status.get(), "dma_largest", heap_caps_get_largest_free_block(dma));
  cJSON_AddNumberToObject(status.get(), "dma_alloc_failures", last_allocation_failure().dma_count);
  cJSON_AddBoolToObject(status.get(), "session_progress",
                        session_started && !health.session.late(now(), 5000));
#if PIKOO_CAMERA_COMPANION
  cJSON_AddStringToObject(status.get(), "profile",
      PIKOO_PREVIEW_QVGA ? "pikoo-k1-qvga-v2" :
      PIKOO_LIVE_VIDEO ? "pikoo-k1-live-v2" : "pikoo-k1-voice-v2");
  cJSON_AddBoolToObject(status.get(), "auto_sleep", power.enabled());
  cJSON_AddNumberToObject(status.get(), "power_blockers", power.reasons());
  cJSON_AddBoolToObject(status.get(), "audio_powered", board::audio_powered());
  cJSON_AddBoolToObject(status.get(), "wake_listening", local_wake_capture());
  cJSON_AddStringToObject(status.get(), "keys", "K1_call K2_photo K3_library");
  cJSON_AddBoolToObject(status.get(), "call_key_ready", call_key_ready);
  cJSON_AddBoolToObject(status.get(), "key_guard", keys_block_send);
#endif
  const auto last = history.latest();
  cJSON_AddStringToObject(status.get(), "board_id", pikoo::hardware::Name);
  cJSON_AddNumberToObject(status.get(), "wake_inferences", wake_inference_count());
  cJSON_AddNumberToObject(status.get(), "wake_hits", wake_detection_count());
  cJSON_AddNumberToObject(status.get(), "wake_errors", wake_error_count());
  cJSON_AddNumberToObject(status.get(), "boot_id", boot_id);
  cJSON_AddNumberToObject(status.get(), "uptime_ms", now());
  cJSON_AddNumberToObject(status.get(), "uploaded_samples", uploaded_samples);
  cJSON_AddNumberToObject(status.get(), "live_attempts", reconnect_count);
#if PIKOO_CAMERA_COMPANION
  cJSON_AddNumberToObject(status.get(), "live_quiet_ms", live_quiet_ms.load());
  cJSON_AddNumberToObject(status.get(), "live_idle_blockers", live_idle_blockers.load());
#endif
  cJSON_AddBoolToObject(status.get(), "wake_test", local_wake_test());
  cJSON_AddBoolToObject(status.get(), "uploading", uploading);
  cJSON_AddBoolToObject(status.get(), "muted", muted);
  cJSON_AddNumberToObject(status.get(), "reset_reason", int(esp_reset_reason()));
  cJSON_AddNumberToObject(status.get(), "session_id", last.session);
  cJSON_AddStringToObject(status.get(), "wake_source", name(last.wake.source));
  cJSON_AddNumberToObject(status.get(), "wake_score_at_trigger", last.wake.score);
  cJSON_AddNumberToObject(status.get(), "wake_audio_rms", last.wake.rms);
  cJSON_AddNumberToObject(status.get(), "button_duration_ms", last.wake.duration);
  cJSON_AddStringToObject(status.get(), "last_session_phase", last.phase);
  cJSON_AddStringToObject(status.get(), "last_disconnect_reason", last.reason);
  cJSON_AddNumberToObject(status.get(), "ws_close_code", last.close);
  cJSON_AddBoolToObject(status.get(), "greeting_requested", last.requested);
  cJSON_AddBoolToObject(status.get(), "greeting_audio_received", last.received);
  cJSON_AddNumberToObject(status.get(), "audio_rx_errors", board::capture_errors());
  cJSON_AddNumberToObject(status.get(), "audio_tx_errors", board::playback_errors());
#if PIKOO_DRIVER_JD9853
  cJSON_AddBoolToObject(status.get(), "screen_sleep", board::lcd147::panel_asleep());
  cJSON_AddBoolToObject(status.get(), "backlight_held_low", board::lcd147::backlight_held_low());
  cJSON_AddBoolToObject(status.get(), "backlight_signal_high", board::lcd147::backlight_signal_high());
  cJSON_AddNumberToObject(status.get(), "backlight_errors", board::lcd147::backlight_errors());
#else
  cJSON_AddBoolToObject(status.get(), "screen_sleep", screen_sleep);
#endif
  for (const auto &e : extensions)
    cJSON_AddStringToObject(status.get(), e.id,
                            pikoo::plugin_state_name(e.state()));
  cJSON_AddStringToObject(status.get(), "eyes",
                          !PIKOO_VIEW_EYES ? "absent"
                          : !display_enabled                    ? "disabled"
                          : display_ready                       ? "ready"
                                          : "unavailable");
#if PIKOO_HAS_SD
  cJSON_AddNumberToObject(status.get(), "sd_retries", sd_retries.load());
  cJSON_AddNumberToObject(status.get(), "sd_disconnects", sd_disconnects.load());
  cJSON_AddNumberToObject(status.get(), "sd_generation", file_generation.load());
  cJSON_AddBoolToObject(status.get(), "sd_busy", sd_request.load() != sd_completed.load());
  cJSON_AddBoolToObject(status.get(), "sd_mounted", sd_ready);
  cJSON_AddNumberToObject(status.get(), "sd_capacity_bytes", sd_ready ? sd_bytes.load() : 0);
  cJSON_AddStringToObject(status.get(), "sd_error", esp_err_to_name(sd_error));
#endif
#if PIKOO_DRIVER_JD9853
  const auto rotation = board::lcd147::rotation();
  const auto panel = board::lcd147::panel(rotation);
  cJSON_AddStringToObject(status.get(), "display_panel", "jd9853-1.47");
  cJSON_AddNumberToObject(status.get(), "display_width", panel.width);
  cJSON_AddNumberToObject(status.get(), "display_height", panel.height);
  cJSON_AddNumberToObject(status.get(), "display_rotation", rotation);
  cJSON_AddBoolToObject(status.get(), "display_usb_host",
                        usb_serial_jtag_is_connected());
  cJSON_AddBoolToObject(status.get(), "display_visible", board::lcd147::screen_visible());
#endif
#if PIKOO_HAS_CAMERA
#if PIKOO_LIBRARY
  cJSON_AddBoolToObject(status.get(), "shelf_open", shelf_open.load());
#endif
  cJSON_AddBoolToObject(status.get(), "camera_preview", preview_ready(now()));
  cJSON_AddNumberToObject(status.get(), "camera_preview_drops", pikoo::camera::preview_drops());
  cJSON_AddNumberToObject(status.get(), "camera_preview_resets", pikoo::camera::preview_resets());
  cJSON_AddStringToObject(status.get(), "camera_last_drop", pikoo::camera::last_preview_drop());
#if PIKOO_DRIVER_JD9853
  cJSON_AddBoolToObject(status.get(), "screen_dim", reduced_light);
#endif
  cJSON_AddStringToObject(status.get(), "photo_stage", camera_active ? "preview" : "idle");
  cJSON_AddNumberToObject(status.get(), "camera_preview_frames", pikoo::camera::preview_frames());
  cJSON_AddNumberToObject(status.get(), "camera_display_frames", preview_displayed);
  cJSON_AddNumberToObject(status.get(), "preview_width", preview_width);
  cJSON_AddNumberToObject(status.get(), "preview_height", preview_height);
  cJSON_AddNumberToObject(status.get(), "display_gap_max_us", preview_gap_us.peak);
#if PIKOO_MOMENTS
  cJSON_AddNumberToObject(status.get(), "snapshot_pending", snapshots.pending());
  cJSON_AddNumberToObject(status.get(), "snapshot_peak", snapshots.peak());
  cJSON_AddNumberToObject(status.get(), "snapshot_queued", snapshot_stats.queued);
  cJSON_AddNumberToObject(status.get(), "snapshot_saved", snapshot_stats.saved);
  cJSON_AddNumberToObject(status.get(), "snapshot_uncertain", snapshot_stats.uncertain);
  cJSON_AddNumberToObject(status.get(), "photo_links_saved", snapshot_stats.linked);
  cJSON_AddNumberToObject(status.get(), "snapshot_failed", snapshot_stats.failed);
#endif
  cJSON_AddNumberToObject(status.get(), "camera_first_frame_ms", preview_first_ms);
  cJSON_AddNumberToObject(status.get(), "camera_preview_latency_ms", preview_latency_ms);
  cJSON_AddNumberToObject(status.get(), "camera_decode_us", pikoo::camera::preview_decode_us());
  cJSON_AddNumberToObject(status.get(), "http_deferred", pikoo::runtime::deferred.load());
  cJSON_AddNumberToObject(status.get(), "active_transports",
                          unsigned(ws_established) + pikoo::HttpClient::active());
  cJSON_AddNumberToObject(status.get(), "camera_preview_fps",
                          preview_ready(now()) ? preview_fps_x10.load() / 10. : 0.);
  cJSON_AddNumberToObject(status.get(), "internal_largest",
                         heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  cJSON_AddNumberToObject(status.get(), "internal_min",
                         heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
  cJSON_AddNumberToObject(status.get(), "psram_peak",
                         heap_caps_get_total_size(MALLOC_CAP_SPIRAM) -
                         heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM));
  cJSON_AddNumberToObject(status.get(), "playback_gaps", playback_gaps);
  cJSON_AddNumberToObject(status.get(), "playback_gap_max_us", playback_gap_max_us);
  cJSON_AddNumberToObject(status.get(), "audio_queue_errors", audio_queue_errors);
  cJSON_AddStringToObject(status.get(), "camera_error", pikoo::camera::error());
#endif
  cJSON_AddStringToObject(status.get(), "interaction_preset", pikoo::hardware::Interaction);
  cJSON_AddStringToObject(status.get(), "display_view", pikoo::hardware::DisplayView);
  auto *drivers = cJSON_AddObjectToObject(status.get(), "drivers");
  if (drivers) {
    for (const auto &entry : pikoo::hardware::Drivers) {
      if (!entry.instance)
        break;
      auto *details = cJSON_AddObjectToObject(drivers, entry.instance);
      if (details) {
        cJSON_AddStringToObject(details, "driver", entry.driver);
        cJSON_AddStringToObject(details, "model", entry.model);
      }
    }
  }
#if PIKOO_CAMERA_COMPANION
  cJSON_AddBoolToObject(status.get(), "boot_auto_allowed", pikoo::diagnostic::boot_auto_allowed);
  cJSON_AddNumberToObject(status.get(), "previous_unstable_boots", journal.previous_unstable());
  cJSON_AddStringToObject(status.get(), "previous_boot_fault", journal.previous);
  cJSON_AddBoolToObject(status.get(), "camera_button_feedback",
                        now() < camera_button_feedback_until.load());
  cJSON_AddBoolToObject(status.get(), "camera_key_ready", camera_key_ready);
  cJSON_AddBoolToObject(status.get(), "library_key_ready", library_key_ready);
#if PIKOO_LIVE_VIDEO
  const auto &metrics=pikoo::live_media::stats;
  cJSON_AddBoolToObject(status.get(),"rtc",rtc_enabled);
  cJSON_AddBoolToObject(status.get(),"rtc_permitted",rtc_lens.load()!=0);
  cJSON_AddBoolToObject(status.get(),"rtc_sharing",video_sharing());
  cJSON_AddNumberToObject(status.get(),"rtc_tx",metrics.up);
  cJSON_AddNumberToObject(status.get(),"rtc_mic",metrics.mic);
  cJSON_AddNumberToObject(status.get(),"mic_starvations",metrics.mic_starvations);
  cJSON_AddNumberToObject(status.get(),"rx_overruns",board::capture_overruns());
  cJSON_AddNumberToObject(status.get(),"rtc_silence",metrics.silence);
  cJSON_AddNumberToObject(status.get(),"rtc_optional_errors",metrics.optional_errors);
  cJSON_AddNumberToObject(status.get(),"rtc_rx",metrics.down);
  cJSON_AddNumberToObject(status.get(),"rtc_rx_full",metrics.rx_full);
  cJSON_AddNumberToObject(status.get(),"rtc_rx_pending",metrics.rx_pending);
  cJSON_AddNumberToObject(status.get(),"rtc_rx_peak",metrics.rx_peak);
  cJSON_AddNumberToObject(status.get(),"rtc_max_gap_ms",metrics.peak_gap);
  cJSON_AddNumberToObject(status.get(),"rtc_frames",metrics.frames);
  cJSON_AddNumberToObject(status.get(),"rtc_offered",metrics.offered);
  cJSON_AddNumberToObject(status.get(),"rtc_captured",metrics.captured);
  cJSON_AddNumberToObject(status.get(),"rtc_video_unchanged",metrics.unchanged);
  cJSON_AddNumberToObject(status.get(),"rtc_video_refresh",metrics.refreshed);
  cJSON_AddNumberToObject(status.get(),"rtc_drop",metrics.dropped);
  cJSON_AddNumberToObject(status.get(),"rtc_encode_us",metrics.encode_us);
  cJSON_AddNumberToObject(status.get(),"rtc_video_slow",metrics.slow);
  cJSON_AddNumberToObject(status.get(),"rtc_video_peak_ms",metrics.send_peak_ms);
  cJSON_AddNumberToObject(status.get(),"rtc_video_expired",metrics.expired);
  cJSON_AddNumberToObject(status.get(),"rtc_video_cancelled",metrics.cancelled);
  cJSON_AddNumberToObject(status.get(),"rtc_video_reports",metrics.video_rtp.reports);
  cJSON_AddNumberToObject(status.get(),"rtc_video_markers",metrics.video_rtp.markers);
  cJSON_AddNumberToObject(status.get(),"rtc_video_covered",metrics.video_rtp.covered);
  cJSON_AddNumberToObject(status.get(),"rtc_video_peak_loss",metrics.video_rtp.peak_loss);
  cJSON_AddNumberToObject(status.get(),"rtc_video_fraction",metrics.video_rtp.fraction);
  cJSON_AddNumberToObject(status.get(),"rtc_video_nack",metrics.video_rtp.nack);
  cJSON_AddNumberToObject(status.get(),"rtc_video_pli",metrics.video_rtp.pli);
  cJSON_AddNumberToObject(status.get(),"rtc_video_gaps",metrics.video_rtp.gaps);
  cJSON_AddNumberToObject(status.get(),"rtc_frame_peak_ms",metrics.frame_peak_ms);
  cJSON_AddNumberToObject(status.get(),"rtc_frame_late",metrics.late);
  cJSON_AddNumberToObject(status.get(),"rtc_stale_runs",metrics.stale_runs);
  cJSON_AddNumberToObject(status.get(),"rtc_opening_pending_ms",metrics.opening_pending_ms);
  cJSON_AddNumberToObject(status.get(),"rtc_opening_peak_ms",metrics.opening_peak_ms);
  cJSON_AddNumberToObject(status.get(),"rtc_video_errors",metrics.video_errors);
  cJSON_AddNumberToObject(status.get(),"rtc_video_fault",metrics.video_fault);
  cJSON_AddNumberToObject(status.get(),"rtc_started",metrics.opened);
  cJSON_AddNumberToObject(status.get(),"rtc_closed",metrics.closed);
#endif
  cJSON_AddStringToObject(status.get(), "last_key_action", last_key_action.load());
  cJSON_AddStringToObject(status.get(), "interaction", pikoo::camera_companion::name(round_policy.phase()));
  cJSON_AddStringToObject(status.get(), "microphone_mode",
                          !board::microphone_active() ? "off"
                          : uploading ? "live" : "local_wake");
  cJSON_AddBoolToObject(status.get(), "live_open", voice_connected);
#if PIKOO_HAS_WIFI
  cJSON_AddBoolToObject(status.get(), "wifi_radio", pikoo::wifi::radio_running());
  cJSON_AddNumberToObject(status.get(), "wifi_saved", pikoo::wifi::count());
#if PIKOO_WIFI_SETUP
  cJSON_AddBoolToObject(status.get(), "wifi_setup", wifi_setup);
#endif
#endif
  cJSON_AddNumberToObject(status.get(), "live_greetings", live_greetings);
  cJSON_AddNumberToObject(status.get(), "live_farewells", live_farewells);
  cJSON_AddNumberToObject(status.get(), "ringback_bursts",
                         prompts_played[unsigned(RoundPrompt::Ringback)].load());
  cJSON_AddNumberToObject(status.get(), "connected_cues",
                         prompts_played[unsigned(RoundPrompt::Connected)].load());
#endif
  const auto panel_state = display_enabled ? panel_health.load() : Health::Disabled;
  auto camera_state = camera_enabled ? Health::Unprobed : Health::Disabled;
#if PIKOO_HAS_CAMERA
  if (camera_enabled) {
    const auto error = pikoo::camera::error();
    camera_state = !module_seen ? Health::Unprobed : !camera_worker ? Health::Fault :
        pikoo::camera::detected() ? Health::Ready :
        !strcmp(error, "not_probed") ? Health::Unprobed :
        !strcmp(error, "ESP_ERR_NOT_FOUND") ? Health::Missing : Health::Fault;
  }
#endif
  cJSON_AddStringToObject(status.get(), "display_health", health_name(panel_state));
  cJSON_AddStringToObject(status.get(), "camera_health", health_name(camera_state));
  auto presence = [&](const char *key, Health h) {
    if (h == Health::Ready || h == Health::Missing)
      cJSON_AddBoolToObject(status.get(), key, h == Health::Ready);
    else cJSON_AddNullToObject(status.get(), key);
  };
  presence("display_present", panel_state);
  presence("camera_present", camera_state);
  cJSON_AddBoolToObject(status.get(), "memory", family_ready);
  cJSON_AddStringToObject(status.get(), "memory_mode", family_ready ? "persistent" : "session_only");
  cJSON_AddBoolToObject(status.get(), "live_configured",
                        agent_ready && !agent_config.live.url.empty());
  cJSON_AddBoolToObject(status.get(), "llm_configured",
                        agent_ready && !agent_config.llm.url.empty());
  cJSON_AddBoolToObject(status.get(), "search_configured",
                        agent_ready && agent_config.search_enabled);
  usb_diagnostic_line("PIKOO_EXTENSIONS " + pikoo::json(status.get()));
}
void setting_extension(const char *command) {
  for (const auto &e : extensions) {
    const size_t length = strlen(e.id);
    if (strncmp(command, e.id, length) || command[length] != ' ')
      continue;
    const auto value = command + length + 1;
    const bool restore_default = !strcmp(value, "default");
    const bool on =
        restore_default ? plugin_startup_enabled(e) : !strcmp(value, "on");
    if ((!restore_default && !on && strcmp(value, "off")) || !e.compiled) {
      ESP_LOGW("pikoo", "extension change rejected");
      return;
    }
    nvs_handle_t nvs;
    if (nvs_open("extensions", NVS_READWRITE, &nvs) != ESP_OK) {
      ESP_LOGW("pikoo", "extension setting could not be saved");
      return;
    }
    const auto updated =
        restore_default ? nvs_erase_key(nvs, e.id) : nvs_set_u8(nvs, e.id, on);
    const bool saved =
        (updated == ESP_OK ||
         (restore_default && updated == ESP_ERR_NVS_NOT_FOUND)) &&
        nvs_commit(nvs) == ESP_OK;
    nvs_close(nvs);
    if (!saved) {
      ESP_LOGW("pikoo", "extension setting could not be saved");
      return;
    }
#if PIKOO_HAS_SD
    if (on && !strcmp(e.id, "sd") && !files_allowed)
      ESP_LOGI("pikoo", "Card files are readable by anyone with the card. "
                        "Confirm in Files or with files enable.");
#endif
    e.enabled = on;
    if (e.on_change)
      e.on_change(on);
    sync_capture();
    report_extensions();
    return;
  }
  ESP_LOGW("pikoo", "unknown extension");
}
std::atomic<uint64_t> watch_button_until{0};
std::atomic<bool> watch_touch{false}, reset_watch{false};
#if PIKOO_HAS_BUTTON || PIKOO_HAS_TOUCH
void input_task(void *) {
#if PIKOO_HAS_BUTTON && PIKOO_CAMERA_COMPANION
  pikoo::live_media::Controls keys;
  bool watching_keys = false;
  uint64_t retry_keys = 0;
  unsigned key_failures = 0, last_mask = 8;
#elif PIKOO_HAS_BUTTON
  pikoo::Button button(pikoo::hardware::CameraButton);
  bool suppress_button = false, have_button_level = false, watched_down = false;
  esp_err_t watched_error = ESP_OK;
#endif
#if PIKOO_LIBRARY
  uint32_t shelf_held = 0;
#endif
#if PIKOO_HAS_TOUCH && PIKOO_DRIVER_JD9853
  board::lcd147::Gesture gesture;
  board::lcd147::Calibration calibration;
  uint64_t last_trace = 0;
  board::lcd147::TouchBackoff touch_retry;
#endif
#if PIKOO_DRIVER_JD9853
  [[maybe_unused]] board::lcd147::ShutterLatch confirm_latch;
#endif
  while (true) {
    unsigned interval = 5;
    [[maybe_unused]] bool accept_key = false, raw_key = false;
#if PIKOO_HAS_BUTTON
#if PIKOO_CAMERA_COMPANION
    {
      using Event = pikoo::ThreeKeys::Event;
      const auto at = now();
      const bool watching = at < watch_button_until
#if PIKOO_DRIVER_JD9853
                            || calibrate_until.load() != 0
#endif
          ;
      bool k1 = false, camera = false, k3 = false;
      const bool enabled = button_ready && button_enabled;
      const bool sample = enabled && at >= retry_keys;
      const auto reading = sample ? esp_timer_get_time() : 0;
      const auto error = sample ? board::user_buttons_read(k1, camera, k3) : ESP_OK;
      if (sample)
        pikoo::runtime::button_read_us.record(esp_timer_get_time() - reading);
      const bool ok = sample && error == ESP_OK;
      if (sample && !ok) {
        ++pikoo::runtime::button_read_failures;
        if (!key_failures) history.note(at, "key_bus_error", error);
        key_failures = std::min(6u, key_failures + 1);
        retry_keys = at + key_backoff(key_failures, watching || active || awake || power.reasons()!=0);
      } else if (ok) key_failures = 0;
      if (!ok || watching != watching_keys || reset_watch.exchange(false)) {
#if PIKOO_MOMENTS
        snapshots.cancel();
#endif
        keys.reset();
        last_mask = 8;
        watching_keys = watching;
      }
      namespace keys_api = pikoo::live_media;
      using KeyAction = keys_api::Action;
      using KeyPage = keys_api::Page;
      keys_api::View view;
      view.call = call_generation;
      view.muted = muted;
      const auto phase = round_policy.phase();
      if (phase == RoundPhase::Standby && !close_on_sender && !local_wake_test())
        view.page = KeyPage::Idle;
      else if (phase == RoundPhase::Connecting)
        view.page = KeyPage::Dialing;
      else if (phase == RoundPhase::Chat || phase == RoundPhase::Connected)
        view.page = KeyPage::Call;
      else if (phase == RoundPhase::Farewell)
        view.page = KeyPage::Farewell;
#if PIKOO_LIVE_VIDEO
      view.lens = rtc_lens.load();
      view.video = view.lens && rtc_enabled && voice_connected &&
                   phase == RoundPhase::Chat && uploading && !voice_exit && !stop_request;
#endif
#if PIKOO_LIBRARY
      if (shelf_open) {
        view.page = KeyPage::Library;
        view.reading = phase == RoundPhase::Reading || phase == RoundPhase::Connecting;
        view.revision = shelf_shown;
        const auto stamp = shelf_at.load();
        view.confirm = view.revision && view.revision == shelf_revision &&
                       stamp && at >= stamp + 600 && fully_lit(at);
      }
#endif
      const auto action = ok ? keys.update(view, k1, camera, k3, at) : KeyAction::None;
      const auto ev = ok ? keys.edge : pikoo::ThreeKeys::Result{};
#if PIKOO_MOMENTS
      if (ev.first && camera && !k1 && !k3 && !watching && view.video &&
          view.page == KeyPage::Call && !view.muted && camera_key_ready) {
        snapshots.down(now(), view.call, camera_preview && module_seen ? view.lens : 0,
                       files_allowed ? current_card() : 0, agent.memory.photo_target(),
                       std::time(nullptr));
      } else if (!ok || watching || k1 || k3 || ev.duration >= 1000 || !view.video ||
                 view.muted || (keys.idle() && action != KeyAction::Shutter)) {
        snapshots.cancel();
      }
#endif
      keys_block_send = (enabled && ev.blocked) || watching;
      raw_key = ok && (k1 || camera || k3);
      if (ev.pressed)
        history.note(at, ev.pressed == 1 ? "K1_down" : ev.pressed == 2 ? "K2_down" : "K3_down");
      if (ev.released)
        history.note(at, ev.released == 1 ? "K1_up" : ev.released == 2 ? "K2_up" : "K3_up",
                     ev.duration);
      if (!watching && !watch_touch && power.idle() && (!ok || keys.idle())) interval = 50;
#if PIKOO_LIVE_VIDEO
      if (pikoo::live_media::busy()) {
        if (raw_key) pikoo::live_media::cancel();
        keys.reset();
        keys_block_send=true;
      } else
#endif
      if (watching) {
        const unsigned mask = unsigned(k1) | unsigned(camera) << 1 | unsigned(k3) << 2;
        if (ok && (mask != last_mask || ev.event != Event::None)) {
          printf("PIKOO_BUTTON K1=%d K2=%d K3=%d action=%s duration_ms=%u blocked=%d\n",
                 k1, camera, k3, ev.event == Event::Library ? "K3.short" :
                 ev.event == Event::Shutter ? "K2.short" :
                 ev.event == Event::Call ? "K1.hold" :
                 ev.event == Event::Confirm ? "K1.short" :
                 ev.event == Event::Setup ? "K1K2.hold" : "none",
                 unsigned(ev.duration), ev.blocked);
          last_mask = mask;
        }
#if PIKOO_WIFI_SETUP
      } else if (wifi_setup || setup_request || ev.event == Event::Setup) {
        if (wifi_setup && ev.event == Event::Setup) {
          setup_exit = true;
          signal_session();
        } else if (!wifi_setup && action == KeyAction::Setup &&
                   call_key_ready && camera_key_ready &&
                   round_policy.phase() == RoundPhase::Standby) {
          setup_request = true;
          signal_session();
        }
#endif
      } else if (ok) {
#if PIKOO_DRIVER_JD9853
        if (raw_key) {
          if (ev.first && k1) confirm_latch.press(fully_lit(at));
          if (wake_display(at)) confirm_latch.reject();
        }
#endif
        if (ev.event == Event::Library || ev.event == Event::Call || ev.event == Event::Shutter) {
          last_key_action = ev.event == Event::Call ? "K1.hold" :
                            ev.event == Event::Library ? "K3.short" : "K2.short";
          history.note(at, last_key_action.load(), ev.duration);
        }
        if (action == KeyAction::End && call_key_ready) {
          const auto key_started = esp_timer_get_time();
          voice_exit = true;
          uploading = capture_active = false;
#if PIKOO_LIVE_VIDEO
          rtc_lens = 0;
#endif
          ++stream_epoch;
          signal_session();
          board::silence();
          (void)sync_capture();
          pikoo::runtime::key_stop_us.record(esp_timer_get_time() - key_started);
#if PIKOO_MOMENTS
        } else if (action == KeyAction::Shutter && camera_key_ready && !keys_block_send) {
          using board::lcd147::Mark;
          const bool live = module_seen && camera_preview && display_ready &&
              board::lcd147::screen_visible() && !muted && !voice_exit &&
              !stop_request && voice_connected && uploading;
          auto frame = snapshots.release(call_generation, live ? rtc_lens.load() : 0,
                                         files_allowed ? current_card() : 0, ev.duration);
          const auto token = frame.serial;
          bool queued = false;
          if (token) {
            MediaJob job(MediaJob::Photo);
            job.token = token;
            job.generation = frame.card;
            snapshot_stats.frame = uint32_t(frame.frame);
            job.capture = std::move(frame);
            snapshot_stats.show(view.lens, Mark::Busy, at, "none", token);
            queued = queue_file(std::move(job));
            if (!queued) snapshots.complete(token);
          }
          if (queued) {
            ++snapshot_stats.queued;
            history.note(at,"snapshot_frame",snapshot_stats.frame);
          } else {
            ++snapshot_stats.failed;
            snapshot_stats.show(view.lens, Mark::Failed, at, token ? "queue" : snapshots.failure);
            history.note(at,"snapshot_rejected");
          }
          signal_display();
#endif
        } else if (action == KeyAction::Dial && call_key_ready) {
          post_wake({Source::K1, stream_epoch, at, 0, 0, ev.duration});
#if PIKOO_LIBRARY
        } else if (action == KeyAction::OpenLibrary && library_key_ready) {
          shelf_request = true;
          signal_session();
        } else if (action == KeyAction::CloseLibrary || action == KeyAction::StopReading) {
          if (action == KeyAction::StopReading) shelf_stop = true;
          else shelf_exit = true;
          if (phase == RoundPhase::Reading || phase == RoundPhase::Connecting) {
            board::silence();
          }
          signal_session();
        } else if (action == KeyAction::Confirm && call_key_ready && !keys_block_send) {
          shelf_held = view.revision;
          last_key_action = "K1.short";
          accept_key = true;
#endif
        }
        if (ev.event == Event::Library || ev.event == Event::Call || ev.event == Event::Shutter) {
          const auto overdue=ev.duration>1000 ? ev.duration-1000 : 0;
          pikoo::runtime::key_dispatch_us.record(overdue*1000+
              uint32_t(esp_timer_get_time()-int64_t(at*1000)));
        }
      }
    }
#else
    if (reset_watch.exchange(false)) {
      button = pikoo::Button(pikoo::hardware::CameraButton);
      suppress_button = true;
      have_button_level = false;
      watched_error = ESP_OK;
    }
    if (button_ready && button_enabled) {
      bool down = false;
      const auto at = now();
      const auto result = board::user_button_read(down);
      if (at < watch_button_until) {
        if (result != watched_error) {
          printf("PIKOO_BUTTON read=%s\n", esp_err_to_name(result));
          watched_error = result;
        }
        if (result == ESP_OK) {
          const auto action = button.update(down, at);
          if (!have_button_level || down != watched_down ||
              action != pikoo::Button::None) {
            printf("PIKOO_BUTTON down=%d action=%s\n", int(down),
                   action == pikoo::Button::Press ? "short" :
                   action == pikoo::Button::Hold ? "long" : "none");
            watched_down = down;
            have_button_level = true;
          }
        }
      } else if (result == ESP_OK) {
        if (!suppress_button) {
          const auto action = button.update(down, at);
          control_action(action);
        } else if (!down) {
          button = pikoo::Button(pikoo::hardware::CameraButton);
          suppress_button = false;
        }
      }
    } else
      button = pikoo::Button(pikoo::hardware::CameraButton);
#endif
#endif
#if PIKOO_HAS_TOUCH && PIKOO_DRIVER_JD9853
    using namespace board::lcd147;
    const auto sample_at = now();
    const bool calibrating = calibrate_until != 0;
    const bool tracing = sample_at < trace_until;
    bool monitor = watch_touch || tracing || calibrating;
    bool visible_ui = false;
#if PIKOO_LIBRARY
    visible_ui |= shelf_open;
#endif
    const bool read_touch = display_enabled && touch_enabled && touch_ready &&
                            (monitor || (visible_ui && screen_visible()));
    if (calibrating && sample_at >= calibrate_until) {
      calibrate_until = 0;
      gesture.cancel();
      signal_display();
      printf("PIKOO_CALIBRATION timeout\n");
    }
    else if (read_touch && touch_retry.skip_idle(sample_at, monitor || raw_key ||
                                                   accept_key || gesture.down || gesture.locked)) {
      // Keep the key scan at full rate without inventing a touch event.
    } else if (read_touch) {
      if (!raw_key && interval == 50)
        interval = 20;
      uint16_t x = 0, y = 0;
      // The AXS5106L needs a STOP between register selection and data.
      // Avoid overlapping this pair with the ES7210 power/gain sequence.
      // Keys have already been sampled. Never wait here or treat a skipped
      // sample as UP. Release the guard before dispatching any action.
      std::unique_lock<std::mutex> codec(capture_policy_mutex, std::defer_lock);
      const bool due = touch_retry.due(sample_at);
      const bool polling = due && codec.try_lock();
      const auto start = polling ? esp_timer_get_time() : 0;
      const auto sample = polling ? board::touch_read(x, y)
                                  : board::TouchSample::Deferred;
      if (polling) codec.unlock();
      const bool deferred = sample == board::TouchSample::Deferred;
      if (deferred) {
        if (due) ++pikoo::runtime::touch_deferred;
        if (polling) ++pikoo::runtime::touch_bus_busy;
      } else {
        pikoo::runtime::touch_us.record(esp_timer_get_time() - start);
        if (sample != board::TouchSample::Error) touch_retry.clear();
        if (sample == board::TouchSample::Released) touch_retry.released(sample_at);
      }
      const int angle = rotation();
      const auto point = map_touch(angle, x, y);
      const bool down = sample == board::TouchSample::Down;
      if (down || gesture.down || sample != board::TouchSample::Released)
        confirm_latch.reject();
      if (deferred || sample == board::TouchSample::Error ||
          sample == board::TouchSample::Multiple || (down && !point) ||
          raw_key || (down && wake_display(sample_at))) {
        gesture.cancel();
        if (sample == board::TouchSample::Error) {
          ++pikoo::runtime::touch_read_failures;
          if (!touch_retry.misses)
            history.note(sample_at, "touch_read_error", pikoo::runtime::touch_last_code.load());
          if (touch_retry.failed(sample_at) && !board::module_ack()) {
            // Revoke review immediately. Losing touch does not quarantine
            // a healthy SPI controller or strand its graphics task.
            touch_ready = false;
            module_seen = false;
            if (display_ready)
              panel_health = Health::Missing;
            touch_retry.clear();
            history.note(sample_at, "touch_unavailable");
            signal_session();
          }
        }
      } else {
        if (down && point &&
            (watch_touch || (tracing && sample_at >= last_trace + 100))) {
          last_trace = sample_at;
          char line[120];
          int n = snprintf(
              line, sizeof line,
              "PIKOO_TOUCH %u %u\nPIKOO_SCREEN_TOUCH %d %d rotation=%d\n",
              unsigned(x), unsigned(y), point->x, point->y, angle);
          std::lock_guard<std::mutex> lock(usb_output_mutex);
          usb_serial_jtag_write_bytes(line, n, pdMS_TO_TICKS(100));
          watch_touch = false;
        }
        if (calibrating) {
          auto step = calibration_target.load();
          if (down && !gesture.down && step < 5)
            calibration.raw[step] = {x, y};
          if (gesture.update(down, {x, y}, 't', step + 1, false) == 't' &&
              step < 5) {
            if (step == 4) {
              printf("PIKOO_CALIBRATION rotation=%d flip_mask=%d\n", angle,
                     calibration.candidate(angle));
              calibrate_until = 0;
              gesture.cancel();
            } else
              calibration_target = step + 1;
            signal_display();
          }
        } else if (!visible_ui || keys_block_send || !fully_lit(sample_at) ||
                   !screen_visible()) {
          gesture.cancel();
        }
#if PIKOO_LIBRARY
        else if (shelf_open) {
          auto page = shelf_copy();
          const char key = down ? hit(panel(angle), page.screen, *point,
                                      page.buttons, page.ui.tiles)
                                : 0;
          const auto token = library_gate(page.revision)
                                 ? (uint64_t(page.revision) << 1) | 1
                                 : 0;
          const char action = gesture.update(
              down, point.value_or(Point{}), key, token,
              page.screen == Screen::Picture || page.screen == Screen::Grid);
          if (action)
            shelf_post(page.revision, action);
        }
#endif
      }
    } else
      gesture.cancel();
    if (pressed_control.exchange(gesture.pressed) != gesture.pressed)
      signal_display();
#endif
#if PIKOO_HAS_BUTTON && PIKOO_LIBRARY
    // Consume a new K1 release only after the final touch sample.
    if (accept_key && confirm_latch.release() && shelf_open)
      shelf_post(shelf_held, 'k');
#endif
    vTaskDelay(pdMS_TO_TICKS(interval));
  }
}
#endif

void controls_task(void *) {
  char command[512]{};
  size_t used = 0;
  // ESP32-S3 can boot normally after a USJ control-line reset while its USB
  // peripheral stops responding (esp-idf#18996). Reattach once on startup,
  // before installing its driver, so recovery does not require a power cycle.
  // The host sees a brief disconnect; flash, NVS and the CPU are unchanged.
  const usb_serial_jtag_pull_override_vals_t detached{};
  usb_serial_jtag_ll_phy_enable_pull_override(&detached);
  vTaskDelay(pdMS_TO_TICKS(500));
  PERIPH_RCC_ATOMIC() { usb_serial_jtag_ll_reset_register(); }
  usb_serial_jtag_driver_config_t usb{};
  usb.tx_buffer_size = 2048;
  usb.rx_buffer_size = 256;
  const bool usb_ok = usb_serial_jtag_driver_install(&usb) == ESP_OK;
  if (!usb_ok) health.fail(TaskHealth::Usb);
  // Share the installed driver's FIFO ownership with stdout. The default
  // console writes directly to the hardware and busy-waits for large exports.
  if (usb_ok) usb_serial_jtag_vfs_use_driver();
  usb_log_buffer = static_cast<char *>(
      heap_caps_malloc(4096, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (usb_ok && usb_log_buffer) esp_log_set_vprintf(usb_log_write);
  else health.fail(TaskHealth::Usb);
  uint64_t last_tone = 0;
  enum class Transfer { None, Credentials, Import, Recover };
  Transfer transfer = Transfer::None;
  std::string payload;
  pikoo::MemoryTransfer database;
  uint64_t transfer_deadline = 0;
  bool too_long = false, command_overflow = false;
  while (true) {
    database.expire(muted && !awake, now());
    if (transfer != Transfer::None && now() > transfer_deadline) {
      mbedtls_platform_zeroize(payload.data(), payload.size());
      payload.clear();
      transfer = Transfer::None;
      // Discard the tail of the expired payload through the next delimiter.
      command_overflow = true;
    }
    uint8_t c;
    for (unsigned read = 0;
         usb_ok && read < 256 && usb_serial_jtag_read_bytes(&c, 1, read ? 0 :
             (transfer == Transfer::None && !database.pending()
                  ? portMAX_DELAY : pdMS_TO_TICKS(1000))) == 1; ++read) {
#if PIKOO_WIFI_SETUP
      // Exclude USB maintenance transfers while the phone owns configuration.
      std::lock_guard<std::mutex> guard(setup_interlock);
      if (transfer != Transfer::None || database.pending())
        usb_active_until = now() + 30000;
#endif
      const bool usb_safe = muted && !awake && visual_state == State::Muted;
      if (transfer != Transfer::None) {
        if (c == '\r' && payload.empty())
          continue;
        if (c == '\n') {
          bool ok = false, uncertain = false;
          if (usb_safe && !too_long && now() <= transfer_deadline) {
            PowerManager::Lease lease(power, PowerManager::Usb);
            if (transfer == Transfer::Credentials)
              ok = pikoo::provision_agent(payload);
            else if (family_ready) {
              pikoo::StoreOp restore(pikoo::StoreOp::Restore);
              restore.base = payload;
              ok = pikoo::run_memory(restore);
              uncertain = restore.uncertain;
            }
          }
          mbedtls_platform_zeroize(payload.data(), payload.size());
          payload.clear();
          const bool restored = ok && transfer != Transfer::Credentials;
          transfer = Transfer::None;
          ESP_LOGI("pikoo", "agent usb result=%s",
                   ok ? "ok_reboot" : (uncertain ? "uncertain" : "rejected"));
          if (restored) {
            vTaskDelay(pdMS_TO_TICKS(250));
            esp_restart();
          }
        } else if (c != '\r') {
          const auto limit = transfer == Transfer::Credentials
                                 ? pikoo::AgentConfig::Limit
                                 : pikoo::FamilyStore::Capacity;
          if (payload.size() < limit && now() <= transfer_deadline && usb_safe)
            payload.push_back(char(c));
          else
            too_long = true;
        }
        continue;
      }
      if (c == '\r' || c == '\n') {
        if (command_overflow) {
          command_overflow = false;
          used = 0;
          continue;
        }
        if (!used) continue;
        command[used] = 0;
#if PIKOO_LIVE_VIDEO
        if (pikoo::live_media::busy() && strcmp(command,"status")) {
          if (!strcmp(command,"mute") || !strcmp(command,"end"))
            pikoo::live_media::cancel();
          printf("PIKOO_VIDEO busy\n");
          used = 0;
          continue;
        }
#endif
#if PIKOO_WIFI_SETUP
        if (wifi_setup && strcmp(command, "status")) {
          printf("PIKOO_WIFI_SETUP busy\n");
          used = 0;
          continue;
        }
#endif
#if PIKOO_HAS_TOUCH && PIKOO_DRIVER_JD9853
        if (calibrate_until && strcmp(command, "status")) {
          if (!strcmp(command, "touch stop")) {
            calibrate_until = 0;
            signal_display();
          } else
            printf("PIKOO_CALIBRATION busy\n");
          used = 0;
          continue;
        }
#endif
        std::optional<PowerManager::Lease> maintenance;
        if (database.accepts(command) || !strncmp(command, "extension ", 10) ||
            !strncmp(command, "agent ", 6) || !strncmp(command, "memory ", 7) ||
            !strncmp(command, "files ", 6))
          maintenance.emplace(power, PowerManager::Usb);
        int requested_db = 0;
        if (!strncmp(command, "body ", 5)) {
          auto request = pikoo::parse(command + 5);
          auto name = pikoo::text(request.get(), "tool");
          auto args = pikoo::field(request.get(), "arguments");
          if (name.rfind("body_", 0) == 0 && args)
            queue_body(name, pikoo::json(args),
                       pikoo::text(request.get(), "id"));
          else
            ESP_LOGW("body", "invalid_usb_request");
#if PIKOO_LIVE_VIDEO
        } else if (!strcmp(command, "video check") || !strcmp(command, "video route") ||
                   !strcmp(command, "video link") || !strcmp(command, "video card 224") ||
                   !strcmp(command, "video card 320")) {
          const unsigned card_width = !strcmp(command,"video card 224") ? 224u :
                                      !strcmp(command,"video card 320") ? 320u : 0u;
          const bool route = strcmp(command, "video check")!=0;
          if (usb_safe && !active && !round_network && !close_on_sender && !keys_block_send &&
              !backend.busy() && !local_wake_test() &&
              !pikoo::wifi::radio_running() && !board::microphone_active() &&
              !camera_active &&
              !wakes.pending() && (!route || (agent_ready && wifi_enabled && has_networks()))
#if PIKOO_LIBRARY
              && !shelf_open
#endif
              ) {
            usb_active_until = now() + 95000;
            pikoo::live_media::check(power,route ? &agent_config : nullptr,[](bool enable) {
              std::lock_guard<std::mutex> lock(wifi_policy_mutex);
              if (enable && (!muted || round_network || !wifi_enabled)) return false;
              if (enable && !wifi_driver_ready)
                wifi_driver_ready = pikoo::wifi::configure(on_network_lost) == ESP_OK;
              return wifi_driver_ready && pikoo::wifi::set_enabled(enable)==ESP_OK;
            },card_width || !strcmp(command, "video link"),card_width);
          } else
            printf("PIKOO_VIDEO busy\n");
#endif
        } else if (runtime_report(command)) {
          // A read-only snapshot, even when the microphone is on.
        } else if (!strcmp(command, "session trace")) {
          history.dump([](const pikoo::diagnostic::Entry &e) {
            char line[180];
            const auto size = snprintf(line, sizeof line, "PIKOO_SESSION {\"boot\":%u,\"session\":%u,\"ms\":%llu,"
                   "\"event\":\"%s\",\"value\":%d}\n", unsigned(boot_id),
                   unsigned(e.session), (unsigned long long)e.at, e.event, e.value);
            if (size > 0 && size < int(sizeof line)) {
              std::lock_guard<std::mutex> lock(usb_output_mutex);
              usb_serial_jtag_write_bytes(line, size, pdMS_TO_TICKS(10));
            }
          });
#if PIKOO_CAMERA_COMPANION
        } else if (!strcmp(command, "power status") || !strcmp(command, "power stats")) {
          power.report(!strcmp(command, "power stats"));
#endif
        } else if (!strcmp(command, "status")) {
          diagnostics();
          report_extensions();
        } else if (!strncmp(command, "extension ", 10)) {
          setting_extension(command + 10);
#if PIKOO_HAS_BUTTON
        } else if (!strcmp(command, "button check")) {
          if (!button_ready || !button_enabled || awake || wakes.pending()) {
            printf("PIKOO_BUTTON check=%s\n", !button_enabled ? "disabled" :
                   !button_ready ? "unavailable" : "busy");
          } else {
            watch_button_until = now() + 15000;
            reset_watch = true;
            printf("PIKOO_BUTTON check=armed duration_ms=15000\n");
          }
        } else if (!strcmp(command, "button check off")) {
          watch_button_until = 0;
          printf("PIKOO_BUTTON check=off\n");
#endif
#if PIKOO_HAS_RGB
        } else if (!strcmp(command, "rgb status")) {
          report_rgb();
        } else if (!strncmp(command, "rgb test ", 9)) {
          const std::string_view effect(command + 9);
          if (effect == "off" ||
              (rgb_ready && rgb_enabled && !awake && !wakes.pending() &&
               !board::microphone_active() && board::speaker_level() == 0)) {
            if (!board::rgb::test(effect, now()))
              ESP_LOGW("rgb", "Unknown effect");
          } else {
            ESP_LOGW("rgb", "RGB test requires an enabled idle ring");
          }
#endif
        } else if (usb_safe && !strcmp(command,"agent capabilities")) {
          queue_body("usb_caps","{}");
        } else if (usb_safe && !strcmp(command,"agent state")) {
          queue_body("usb_state","{}");
#if PIKOO_HAS_SD
        } else if (!strcmp(command, "files status")) {
          check_media();
          printf("PIKOO_FILES "
                 "{\"mounted\":%d,\"ready\":%d,\"allowed\":%d,\"bytes\":%llu,"
                 "\"free\":%llu,\"error\":%d,\"metadata_names\":%u,"
                 "\"near_limit\":%d,\"operation\":\"%s\"}\n",
                 int(sd_ready), int(files_ready), int(files_allowed),
                 (unsigned long long)sd_bytes.load(),
                 (unsigned long long)sd_free.load(), int(sd_error),
                 metadata_names.load(), int(metadata_names >= pikoo::FileService::MaxNames * 9 / 10),
                 last_file_error.load());
        } else if (usb_safe && (!strcmp(command, "files enable") ||
                                !strcmp(command, "files off"))) {
          bool ok = set_file_consent(!strcmp(command, "files enable"));
          printf("PIKOO_FILES {\"ok\":%d,\"notice\":\"Card files are readable "
                 "by anyone holding the card\"}\n",
                 int(ok));
        } else if (usb_safe && (!strcmp(command, "files inspect") ||
                                !strncmp(command, "files finish ", 13))) {
          MediaJob job(MediaJob::Usb);
          job.generation = current_card();
          const bool finish = !strncmp(command, "files finish ", 13);
          job.maintenance = finish ? MediaJob::Finish : MediaJob::Inspect;
          std::string id = finish ? command + 13 : "";
          if (finish && id.size() <= 8 && id.find_first_not_of("0123456789") == id.npos)
            job.offset = strtoul(id.c_str(), nullptr, 10);
          if ((finish && !job.offset) || !queue_file(std::move(job)))
            printf("PIKOO_FILES {\"error\":\"unavailable\"}\n");
        } else if (usb_safe && (!strcmp(command, "files list") ||
                                !strncmp(command, "files list ", 11))) {
          MediaJob job(MediaJob::Usb);
          job.generation = current_card();
          auto opt = std::string(command[10] ? command + 11 : "");
          if (opt == "photos" || !opt.rfind("photos ", 0)) {
            job.photos = true;
            opt = opt.size() > 6 ? opt.substr(7) : "";
          }
          job.offset = strtoul(opt.c_str(), nullptr, 10);
          if (opt.size() > 8 ||
              opt.find_first_not_of("0123456789") != opt.npos ||
              !queue_file(std::move(job)))
            printf("PIKOO_FILES {\"error\":\"unavailable\"}\n");
#endif
        } else if (usb_safe && database.accepts(command)) {
          auto result = database.request(command, now());
          printf("PIKOO_TRANSFER %s\n", result.c_str());
          if (result == "restored_reboot") {
            vTaskDelay(pdMS_TO_TICKS(250));
            esp_restart();
          }
        } else if (usb_safe && !strncmp(command, "memory ", 7) &&
                   strcmp(command, "memory export")) {
          queue_body("memory_admin", command+7);
        } else if (usb_safe && !strncmp(command, "agent memory ", 13)) {
          queue_body("usb_memory", command + 13);
        } else if (usb_safe && !strncmp(command, "agent ask ", 10)) {
          queue_body("usb_ask", command + 10);
        } else if (PIKOO_DRIVER_JD9853 && display_ready && display_enabled &&
                   !strcmp(command, "display sample")) {
          board::display_sample();
#if PIKOO_DRIVER_JD9853
        } else if (display_ready && display_enabled &&
                   !strcmp(command, "display review")) {
          board::lcd147::show_demo(board::lcd147::Screen::Review);
#endif
#if PIKOO_HAS_TOUCH && PIKOO_DRIVER_JD9853
        } else if (!strcmp(command, "touch trace")) {
          trace_until = now() + 30000;
          printf("PIKOO_TOUCH trace_ms=30000\n");
        } else if (!strcmp(command, "touch stop")) {
          watch_touch = false;
          trace_until = 0;
        } else if (!strcmp(command, "touch calibrate")) {
          if (usb_safe && display_ready && display_enabled && touch_ready &&
              touch_enabled && !active && !round_network && !wakes.pending() &&
              !local_wake_test()
#if PIKOO_HAS_CAMERA
              && !camera_active
#endif
#if PIKOO_LIBRARY
              && !shelf_open && !shelf_request
#endif
          ) {
            screen_sleep = false;
            calibration_target = 0;
            calibrate_until = now() + 60000;
            signal_display();
            printf("PIKOO_CALIBRATION points=5\n");
          } else
            printf("PIKOO_CALIBRATION needs_muted_idle\n");
#endif
        } else if (PIKOO_HAS_TOUCH && touch_ready && touch_enabled &&
                   !strcmp(command, "touch check")) {
          watch_touch = true;
          ESP_LOGI("display", "touch check armed");
        } else if (usb_safe &&
                   (!strcmp(command, "agent provision") ||
                    !strcmp(command, "agent import") ||
                    (family_ready && !strcmp(command, "agent recover")))) {
          transfer = !strcmp(command, "agent provision") ? Transfer::Credentials
                     : !strcmp(command, "agent recover") ? Transfer::Recover
                                                        : Transfer::Import;
          too_long = false;
          transfer_deadline = now() + 30000;
#if PIKOO_WIFI_SETUP
          usb_active_until = transfer_deadline;
#endif
          ESP_LOGI("pikoo", "agent usb ready");
        } else if (usb_safe && !strcmp(command, "agent reboot")) {
          ESP_LOGI("pikoo", "agent usb result=ok_reboot");
          vTaskDelay(pdMS_TO_TICKS(200));
          esp_restart();
        } else if (usb_safe && !strcmp(command, "agent forget")) {
          const bool ok = pikoo::forget_agent_credentials();
          ESP_LOGI("pikoo", "agent usb result=%s",
                   ok ? "ok_reboot" : "rejected");
        } else if (!strcmp(command, "eyes freeze")) {
          display_pause_until = now() + 120000;
          ESP_LOGI("diag", "eyes_frozen=1 duration_ms=120000");
        } else if (!strcmp(command, "eyes resume")) {
          display_pause_until = 0;
          ESP_LOGI("diag", "eyes_frozen=0");
        }
        // Enter only after the session task has published a fully muted state,
        // so a concurrent wake cannot race the test's network-isolation gate.
        else if (!strcmp(command, "wake test on") && wake_enabled && muted &&
                 !awake && !uploading && visual_state == State::Muted
#if PIKOO_CAMERA_COMPANION
                 && !round_network &&
                 round_policy.phase() == RoundPhase::Standby
#endif
        ) {
          wake_test_until_ms = now() + 300000;
          ++stream_epoch;
          wakes.reset();
        } else if (!strcmp(command, "wake test off")) {
          ++stream_epoch;
          wakes.reset();
          quiet_until = now() + 500;
          wake_test_until_ms = 0;
        } else if (!strcmp(command, "tx hold") && uploading) {
          tx_hold_requested = true;
          if (sender_handle) xTaskNotifyGive(sender_handle);
        } else if (!strcmp(command, "wake trace") && wake_enabled &&
                 visual_state == State::Idle && !muted)
          wake_trace_start();
        else if (!strcmp(command, "wake capture") && wake_enabled &&
                 visual_state == State::Idle && !muted)
          wake_capture_start();
        else if (!strcmp(command, "wake"))
#if PIKOO_CAMERA_COMPANION
          printf("PIKOO_WAKE physical_K1_required\n");
#else
          post_wake({Source::USB, stream_epoch, now()});
#endif
        else if (!strcmp(command, "stop")) {
          board::silence();
          cancel_request = true;
        } else if (!strcmp(command, "end")) {
          board::silence();
          gate_off();
          finish_request = true;
          stop_request = true;
          signal_session();
        } else if (!strcmp(command, "mute")) {
          mute_capture();
          board::silence();
          stop_request = true;
          signal_session();
        } else if (!strcmp(command, "unmute")) {
          if (session_started && audio_ready && agent_ready) {
            muted = false;
            sync_capture();
            stop_request = true;
          }
        } else if (!strcmp(command, "tone") && audio_ready && audio_enabled &&
                   visual_state == State::Idle && now() - last_tone > 5000) {
          last_tone = now();
          diagnostic_tone = true;
        } else if (!strcmp(command, "volume low"))
          queue_body("body_set_audio", "{\"mode\":\"gain_db\",\"value\":-36}");
        else if (!strcmp(command, "volume normal"))
          queue_body("body_set_audio", "{\"mode\":\"gain_db\",\"value\":-24}");
        else if (!strcmp(command, "volume higher"))
          queue_body("body_set_audio", "{\"mode\":\"gain_db\",\"value\":-12}");
        else if (!strcmp(command, "volume louder"))
          queue_body("body_set_audio", "{\"mode\":\"gain_db\",\"value\":-6}");
        else if (!strcmp(command, "volume full"))
          queue_body("body_set_audio", "{\"mode\":\"gain_db\",\"value\":0}");
        else if (pikoo::volume_command(command, requested_db)) {
          queue_body("body_set_audio",
                     "{\"mode\":\"gain_db\",\"value\":" + std::to_string(requested_db) + "}");
        } else if (((PIKOO_DRIVER_GC9A01 || PIKOO_DRIVER_JD9853) &&
                    (!strcmp(command, "rotate 90") || !strcmp(command, "rotate 270"))) ||
                   (PIKOO_DRIVER_JD9853 && (!strcmp(command, "rotate 0") ||
                                          !strcmp(command, "rotate 180")))) {
          int angle = atoi(command + 7);
          board::display_rotation(angle);
          nvs_handle_t n;
          if (nvs_open("pikoo", NVS_READWRITE, &n) == ESP_OK) {
            nvs_set_i32(n, "rotation", angle);
            nvs_commit(n);
            nvs_close(n);
          }
        }
        signal_workers();
        signal_session();
        used = 0;
      } else if (used < sizeof(command) - 1 && !command_overflow)
        command[used++] = c;
      else
        command_overflow = true;
    }
    if (!usb_ok) vTaskDelay(portMAX_DELAY);
  }
}
