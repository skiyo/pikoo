// SPDX-License-Identifier: Apache-2.0
// Single writer for session transitions, Agent dispatch and error handling.

#include "conversation_controls.inc"
#if PIKOO_CAMERA_COMPANION
static unsigned foreground_reasons(uint64_t at) {
  unsigned mask = 0;
  if (round_policy.phase() != RoundPhase::Standby || active || awake) mask |= PowerManager::Live;
  if (round_network || backend_http || close_on_sender || radio_stop) mask |= PowerManager::Network;
  if (prompt_pending() || local_tone_active || diagnostic_tone || tone_request)
    mask |= PowerManager::Audio;
  if (at < camera_button_feedback_until || at < camera_hint_until)
    mask |= PowerManager::Display;
#if PIKOO_DRIVER_JD9853
  if (display_ready && display_enabled && !screen_sleep &&
      board::lcd147::demo() != board::lcd147::Screen::Status)
    mask |= PowerManager::Display;
#endif
#if PIKOO_HAS_CAMERA
  if (photo_flow.stage() == PhotoStage::Preview ||
      photo_flow.stage() == PhotoStage::Capture)
    mask |= PowerManager::Camera;
  if (vision_radio || vision_busy) mask |= PowerManager::Vision;
#endif
  return mask;
}
static void wait_session() {
  const auto at = now();
  const unsigned work = foreground_reasons(at);
  const bool wake = board::microphone_active() && !work;
  const unsigned mask = work | (wake ? unsigned(PowerManager::Wake) : 0u);
  static unsigned previous = PowerManager::Boot;
  static uint64_t retry = 0;
  static uint32_t failures = 0;
  if (audio_ready && !(work & (PowerManager::Audio | PowerManager::Live)) &&
      !board::microphone_active() && board::audio_powered() && at >= retry) {
    // The USB and key paths can start capture after the availability check.
    // Serialize power transitions with sync_capture and recheck under the lock.
    std::lock_guard<std::mutex> policy(capture_policy_mutex);
    if (!board::microphone_active() && !board::audio_sleep()) {
      ++power.failures;
      history.note(at, "audio_sleep_error");
      retry = at + 3000;
    } else retry = 0;
  }
  const auto errors = board::resume_errors();
  if (errors != failures) {
    power.failures += errors - failures;
    failures = errors;
    history.note(at, "audio_resume_error");
  }
  if (previous != mask) {
    if (power.foreground(mask)) history.note(at, mask ? "resume" : "standby_idle");
    previous = mask;
    signal_workers();
  }
#if PIKOO_DRIVER_JD9853 && PIKOO_HAS_CAMERA
  // A hangup can park the session in this iteration. Start deferred work
  // here so it does not depend on a future key press. The worker signals
  // the session when its durable receipt is ready.
  if (!pending_records.empty() && !family.photo_pending() && photo_write_idle())
    archive_tick();
#endif
  pikoo::runtime::maintenance_allowed = !work && !wakes.pending() &&
      !family.busy() && !family.photo_pending();
  const uint64_t drain_due = pikoo::runtime::maintenance_allowed ?
      pikoo::compact_when_idle() : 0;
  if (work) {
    // Active streams still have short playback and transport deadlines.
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10));
    return;
  }
  uint64_t delay = portMAX_DELAY;
  auto until = [&](uint64_t deadline) {
    if (deadline) delay = std::min(delay, deadline > at ? deadline - at : uint64_t(1));
  };
  if (at < 30000) until(30000);
#if PIKOO_HAS_WIFI
  until(pikoo::wifi::promotion_deadline());
#endif
  until(family.context_deadline());
  until(family.photo_deadline());
  until(drain_due);
#if PIKOO_LIBRARY
  if (shelf_open && library.until > at)
    until(library.until);
#endif
  until(wake_test_until_ms);
  if (retry > at) until(retry);
  if (wake && quiet_until > at) until(quiet_until);
  if (wakes.pending() || stop_request || voice_exit) return;
  park(health.session, delay == portMAX_DELAY ? portMAX_DELAY : pdMS_TO_TICKS(delay));
}
#endif
#if PIKOO_WIFI_SETUP
// The portal has no route through the Agent. Only a fresh physical chord in
// standby may acquire the radio, mute keyword capture and wake the panel.
static bool setup_tick(uint64_t at) {
  static std::optional<PowerManager::Lease> lease;
  if (setup_request.exchange(false) && !wifi_setup) {
    std::unique_lock<std::mutex> guard(setup_interlock, std::try_to_lock);
    if (!guard || at < usb_active_until || at < watch_button_until ||
        !wifi_enabled || !agent_ready || !display_ready || !display_enabled ||
        !module_seen || calibrate_until || at < display_pause_until ||
        round_policy.phase() != RoundPhase::Standby || awake || active ||
        round_network || close_on_sender || backend.busy() || wakes.pending() || local_wake_test() ||
        stop_request || voice_exit || prompt_pending() || diagnostic_tone ||
        pikoo::wifi::radio_running()
#if PIKOO_HAS_CAMERA
        || camera_active || vision_busy
#endif
#if PIKOO_LIBRARY
        || shelf_open
#endif
        ) return false;
    {
      std::lock_guard<std::mutex> pending(body_queue_mutex);
      if (!body_queue.empty()) return false;
    }
    setup_exit = false;
    wifi_setup = true;
    guard.unlock();
    lease.emplace(power, PowerManager::Network);
    wakes.reset();
    sync_capture();
    signal_audio();
    screen_sleep = false;
    board::lcd147::show_demo(board::lcd147::Screen::Status);
    wifi_driver_ready = pikoo::wifi::configure(on_network_lost) == ESP_OK;
    if (!board::microphone_active() && wifi_driver_ready && pikoo::wifi::start_setup(at)) {
      history.note(at, "wifi_setup_open");
      last_key_action = "K1K2.hold";
      signal_display();
    } else {
      history.note(at, "wifi_setup_failed");
      setup_exit = true;
    }
  }
  if (!wifi_setup) return false;
  if (setup_exit || !display_ready || !display_enabled || !module_seen ||
      !button_ready || !button_enabled || !wifi_enabled)
    pikoo::wifi::end_setup();
  else
    pikoo::wifi::poll(at);
  if (pikoo::wifi::setting_up()) {
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(80));
    return true;
  }
  wakes.reset();
  quiet_until = now() + 500;
  reset_watch = true;
  wifi_setup = false;
  lease.reset();
  history.note(now(), "wifi_setup_close");
  sync_capture();
  signal_workers();
  signal_display();
  return false;
}
#endif
void session_task(void *) {
  uint32_t usb_memory_counter = 0;
#if PIKOO_HAS_DISPLAY
  DisplayWatch display_watch;
#endif
#if PIKOO_HAS_CAMERA
  bool camera_stalled = false;
#endif
#if PIKOO_CAMERA_COMPANION
  std::string deferred_usb_ask;
  uint64_t usb_join_until = 0;
  bool usb_link = false;
  round_standby();
#endif
  while (true) {
    const auto loop_start_us = esp_timer_get_time();
    pikoo::runtime::maintenance_allowed = false;
    ++session_steps;
    const auto check_at = now();
    health.session.beat(check_at);
#if PIKOO_CAMERA_COMPANION && PIKOO_HAS_WIFI
    if (close_on_sender && !force_shutdown &&
        loop_start_us - close_started_us >= 400000) {
      std::unique_lock<std::mutex> guard(close_guard, std::try_to_lock);
      if (guard && close_on_sender && tls_transport) {
        force_shutdown = true;
        pikoo::abort_tunnel(tls_transport);
      }
    }
#endif
    family.expire(check_at);
    family.pump();
    pikoo::runtime::pending = family.backlog();
#if PIKOO_HAS_SD
    if (!backend.busy() || backend.token() != writing_token)
      writing_token = 0;
    media_tick();
#endif
#if PIKOO_DRIVER_JD9853 && PIKOO_HAS_CAMERA
    archive_tick();
    pikoo::runtime::photo_backlog = pending_records.size();
    pikoo::runtime::photo_uncertain = family.photo_overdue();
#endif
#if !PIKOO_CAMERA_COMPANION
    pikoo::runtime::maintenance_allowed = family_ready && !active && !awake &&
        !family.busy() && !family.photo_pending();
    if (pikoo::runtime::maintenance_allowed) pikoo::compact_when_idle();
#endif
    if (active && voice_connected && !net_down) {
      if (const auto reason = health.voice_stall(check_at)) {
        history.finish(check_at, reason);
        uploading = false;
        net_down = true;
      }
    }
#if PIKOO_HAS_DISPLAY
#if PIKOO_DRIVER_JD9853
    if (panel_recovery.state==PanelRecovery::Restored) {
#if PIKOO_HAS_CAMERA
      auto current=photo_snapshot();
      publish_photo(current.image,current.message,current.answer);
#endif
      review_after = check_at+600;
      panel_recovery.state=PanelRecovery::Running;
      panel_health=Health::Ready;
      module_seen=true;
      touch_ready=bool(PIKOO_HAS_TOUCH);
      display_ready=true;
      board::display_enable(display_enabled);
      history.note(check_at,"display_recovered");
      signal_display();
#if PIKOO_HAS_CAMERA
#if PIKOO_LIVE_VIDEO
      panel_recovery.reopen=false;
#else
      if (panel_recovery.reopen.exchange(false) && photo_flow.stage()==PhotoStage::Idle)
        open_viewfinder(check_at);
#endif
#endif
    } else if (panel_recovery.state==PanelRecovery::Fault &&
               panel_health==Health::Recovering) {
      panel_health=Health::Fault;
      panel_recovery.reopen=false;
      history.note(check_at,"display_isolated");
    }
#endif
    // A concurrent TLS handshake can delay a strip. Only defer the soft
    // probe. Both the driver's DMA timeout and the 8 s hard limit still apply.
    const auto display_check = display_watch.check(
        health.display, check_at,
        (power.reasons() & (PowerManager::Database | PowerManager::Vision)) != 0 ||
        pikoo::runtime::session_us.last.load() > 20000);
    if (display_ready && display_check == DisplayWatch::Probe) {
      history.note(check_at, "display_late", int(power.reasons()));
      if (graphics_handle) xTaskNotifyGive(graphics_handle);
    }
    if (display_ready && display_check == DisplayWatch::Recovered)
      history.note(check_at, "display_resumed");
    if (display_ready && display_check == DisplayWatch::Stalled) {
      // Isolate the backlight independently of SPI and its DMA buffers.
#if PIKOO_DRIVER_JD9853
      display_fault();
#endif
      display_ready = module_seen = touch_ready = false;
      panel_health = Health::Fault;
      health.fail(TaskHealth::Display);
      history.note(check_at, "display_stall");
    }
#endif
#if PIKOO_WIFI_SETUP
    if (setup_tick(check_at)) continue;
#endif
#if PIKOO_HAS_WIFI
    pikoo::wifi::poll(check_at);
#endif
#if PIKOO_HAS_CAMERA
    // The sensor loop blocks while acquiring a still. Honor the dedicated
    // 18 s deadline instead of disabling an otherwise healthy worker at 8 s.
    if (camera_stalled && pikoo::camera::progressing(check_at)) {
      camera_worker = true;
      camera_stalled = false;
      history.note(check_at, "camera_recovered");
    }
    if (camera_worker && (photo_flow.stage() == PhotoStage::Preview ||
                          (photo_flow.stage() == PhotoStage::Capture &&
                           photo_flow.expired(check_at))) &&
        !pikoo::camera::progressing(check_at)) {
      camera_stalled = true;
      camera_worker = false;
      health.fail(TaskHealth::Camera);
      history.note(check_at, "camera_stall");
    }
#endif
#if PIKOO_CAMERA_COMPANION
    if (audio_ready && !health.playback.late(check_at, 3000) &&
        !health.processing.late(check_at, 2000)) journal.tick(check_at);
#endif
    const auto expiry = wake_test_until_ms.load();
    if (expiry && now() >= expiry) {
      ++stream_epoch;
      wakes.reset();
      quiet_until = now() + 500;
      auto expected = expiry;
      wake_test_until_ms.compare_exchange_strong(expected, 0);
    }
    const bool disconnected = network_lost.exchange(false);
    if (disconnected) {
      backend.network_unavailable();
      cancel_backend();
    }
    if (tone_complete.exchange(false) && active && session.ready && !muted &&
        capture_active && board::microphone_active() &&
#if PIKOO_CAMERA_COMPANION
        round_policy.phase() == RoundPhase::Chat &&
#endif
        !interaction.closing())
      { uploading = true; signal_audio(); }
    const bool stopping = stop_request.exchange(false);
    if (stopping) {
      wakes.reset();
#if PIKOO_CAMERA_COMPANION
      if (!deferred_usb_ask.empty())
        printf("PIKOO_AGENT_REPLY {\"error\":\"unavailable\"}\n");
      deferred_usb_ask.clear();
      usb_link = false;
#if PIKOO_HAS_CAMERA
      if (photo_flow.stage() == PhotoStage::Sending && muted)
        photo_error(now(), "CANCELLED");
#endif
      round_standby();
#else
      end_socket();
      interaction.reset();
#endif
      if (finish_request.exchange(false)) {
        if (agent_ready)
          family.clear_context();
      }
      muted ? session.mute() : session.stop();
      next_retry = 0;
    }

#if PIKOO_CAMERA_COMPANION
    if (voice_exit) {
      wakes.reset();
      cancel_request = false;
      manual_hangup(now());
      voice_exit = false;
    } else if (const auto wake = wakes.take(stream_epoch, now(), stopping || muted || stop_request ||
                                            local_wake_test())) {
#if PIKOO_LIBRARY
#if PIKOO_LIVE_VIDEO
      if (wake.source==Source::K1 && photo_flow.stage()==PhotoStage::Sending) {
        reset_photo();
        shelf_request=true;
      } else if (wake.source==Source::K1 && !video_requested && camera_active) {
        reset_photo();
        conversation_press(now(),wake);
      } else if (shelf_open) {
#else
      if (shelf_open && !album_open) {
#endif
        const bool reading = reader_pending();
        close_library();
        round_standby();
        if (!reading && wake.source == Source::K1) conversation_press(now(), wake);
      } else
#endif
          if (wake.source == Source::K1)
        conversation_press(now(), wake);
      else if (round_policy.phase() == RoundPhase::Standby &&
               (wake.source != Source::Keyword || local_wake_capture()))
        round_connect(RoundPrompt::Ringback, now(), wake);
    }
#if PIKOO_HAS_CAMERA
#if PIKOO_LIVE_VIDEO
    lens_tick(now());
#endif
    tick_photo(now(), disconnected);
#else
    if (photo_press.exchange(false)) {
      const auto at = now();
      {
        camera_button_feedback_until = at + 2200;
#if PIKOO_DRIVER_JD9853
        board::lcd147::show_demo(board::lcd147::Screen::Status);
#endif
        rgb_failure();
      }
    }
#endif
#if PIKOO_LIBRARY
    library_tick(now());
#endif
    if (cancel_request.exchange(false) && round_policy.phase() == RoundPhase::Chat)
      agent.interrupt(now());
    const auto at = now();
    const auto opened = net_open_at.exchange(0);
    const bool start_live = opened && active && round_policy.websocket_ready(opened);
    switch (round_policy.tick(at, {prompt_pending(), prompt_played == prompt_request,
                                   net_down || overflow, voice_connected, active,
                                   round_network && wifi_enabled && agent_ready && audio_ready,
                                   !close_on_sender && network_ready() && time(nullptr) >= 1700000000,
                                   narration_drained(at)})) {
    case RoundAction::Ringback:
      request_prompt(RoundPrompt::Ringback);
      break;
    case RoundAction::OpenLive:
      begin(false);
      break;
    case RoundAction::Listen:
      start_listening();
      break;
    case RoundAction::Offline:
      round_offline(at);
      break;
    case RoundAction::Greet:
      start_narration(Narration::Greeting, at);
      break;
    case RoundAction::Standby:
      round_standby();
      break;
    default:
      break;
    }
#else
    if (const auto wake = wakes.take(stream_epoch, now(), stopping || muted || active || stop_request ||
                                     local_wake_test() || session.state == State::AuthError)) {
      history.begin(wake);
      next_retry = 0;
      if(screen_sleep.exchange(false) && display_ready && display_enabled) board::display_enable(true);
      interaction.wake();
      begin();
    }
    if (cancel_request.exchange(false) && active)
      begin();
    const bool start_live = net_open_at.exchange(0) != 0;
#endif
    if (start_live && active && !net_down && !overflow) {
#if PIKOO_HAS_CAMERA
#if PIKOO_LIVE_VIDEO
      constexpr bool photo_controls=false;
#else
      const bool photo_controls=photo_screen_ready();
#endif
#else
      constexpr bool photo_controls = false;
#endif
      start_control = true;
      agent.start(now(), interaction.greeting_pending(),
                  agent_config.audio_rate, photo_controls
#if PIKOO_LIBRARY
                  , reader_pending()
#endif
      );
      start_control = false;
    }
    if (overflow.exchange(false) && active) {
      net_down = true;
      ESP_LOGW("pikoo", "bounded queue overflow reason=%d send_us=%lu queue=%u",
               overflow_reason.load(), (unsigned long)send_last_us.load(),
               unsigned(upload_queue ? uxQueueMessagesWaiting(upload_queue) : 0));
    }
    if (net_down.exchange(false) && active) {
#if PIKOO_CAMERA_COMPANION
      if (round_policy.phase() == RoundPhase::Farewell)
        round_standby();
      else
        round_offline(now());
#else
      int code = close_code;
      bool farewell = interaction.closing();
      end_socket();
      session.ready = false;
      if (!farewell)
        rgb_failure();
      if (farewell) {
        interaction.reset();
        session.stop();
        next_retry = 0;
        ESP_LOGI("pikoo", "farewell disconnected; standby");
      } else if (code == 4003)
        session.state = State::AuthError;
      else {
        session.state = State::Offline;
        next_retry = now() +
                     (code == 429 ? 60000
                                  : std::min<unsigned>(
                                        30000, 1000u << std::min<unsigned>(
                                                   retries++, 5))) +
                     esp_random() % 500;
      }
#endif
    }
    if (next_retry && now() >= next_retry && network_ready() && !muted) {
      next_retry = 0;
      begin();
    }
    if (active && session.ready && now() - connecting_at > 30000)
      retries = 0;
    if (active && session.state == State::Connecting &&
        now() - connecting_at > 30000)
      net_down = true;
    // A burst of downstream speech must not postpone microphone upload until
    // the entire receive backlog has been decoded.
    std::string message;
    pikoo::pump_bounded(
        2,
        [&] {
          std::lock_guard<std::mutex> lock(in_mutex);
          if (incoming.empty())
            return false;
          message = std::move(incoming.front());
          incoming.pop_front();
          return true;
        },
        [&] {
          auto started = esp_timer_get_time();
          agent.receive(message, now());
          receive_max_us = std::max(receive_max_us.load(),
                                    uint32_t(esp_timer_get_time() - started));
        });
#if PIKOO_LIVE_VIDEO
    for (int i=0;i<6 && rtc_enabled && session.ready && !net_down;++i) {
      std::vector<int16_t> pcm;
      {
        std::lock_guard<std::mutex> lock(in_mutex);
        if (rtc_audio.empty()) break;
        pcm=std::move(rtc_audio.front());
        rtc_audio.pop_front();
        pikoo::live_media::stats.rx_pending=rtc_audio.size();
      }
      play_local_pcm(pcm.data(),pcm.size()*2);
    }
#endif
    if (playback_activity.consume()) session.last_activity = now();
    session.last_activity = std::max(session.last_activity, speech_at.load());
    if (session.ready && uploading && !net_down
#if PIKOO_CAMERA_COMPANION
        && round_policy.phase() == RoundPhase::Chat
#endif
        )
      session.state =
          board::output_level() > .003f ? State::Speaking : State::Listening;
    {
      std::deque<pikoo::HttpResult> results;
      {
        std::lock_guard<std::mutex> lock(backend_mutex);
        results.swap(backend_results);
      }
      for (const auto &result : results)
        backend.complete(result, now());
    }
    {
      std::deque<BodyRequest> requests;
      {
        std::lock_guard<std::mutex> lock(body_queue_mutex);
        requests.swap(body_queue);
      }
#if PIKOO_CAMERA_COMPANION
      if (!deferred_usb_ask.empty()) {
        if (now() >= usb_join_until || !muted || round_policy.phase() != RoundPhase::Standby) {
          deferred_usb_ask.clear();
          printf("PIKOO_AGENT_REPLY {\"error\":\"unavailable\"}\n");
        } else if (network_ready() && time(nullptr) >= 1700000000) {
          requests.push_front({"usb_ask", std::move(deferred_usb_ask), {}});
          deferred_usb_ask.clear();
        }
      }
#endif
      for (const auto &r : requests) {
        if(r.name=="usb_caps" || r.name=="usb_state") {
          if(muted && !awake) printf("PIKOO_DEVICE %s\n",(r.name=="usb_caps"?plugin_runtime.capabilities.snapshot():device_status()).c_str());
        } else if (r.name=="memory_admin") {
          if (family_ready && muted && !awake)
            family.submit([args=r.args](auto &v){return v.maintenance(args);},
              [](auto &value){printf("PIKOO_AGENT_MEMORY %s\n",value.c_str());});
          else printf("PIKOO_AGENT_MEMORY {\"error\":\"unavailable\"}\n");
        } else if (r.name == "usb_memory") {
          if (family_ready && muted && !awake) {
            auto id = "usb-" + std::to_string(boot_id) + "-" +
                      std::to_string(++usb_memory_counter);
            auto req=pikoo::parse(r.args);
            auto tool=pikoo::text(req.get(),"tool");
            family.submit([id,tool,args=r.args](auto &v){
              return tool.rfind("memory_",0)==0 ? v.call(id,tool,args) : R"({"error":"unknown_tool"})";
            }, [](auto &value){printf("PIKOO_AGENT_MEMORY %s\n",value.c_str());});
          } else
            printf("PIKOO_AGENT_MEMORY {\"error\":\"unavailable\"}\n");
        } else if (r.name == "body_probe" || r.name == "usb_ask") {
          if (local_wake_test() || !backend_handle) continue;
          bool usb = r.name == "usb_ask";
#if PIKOO_CAMERA_COMPANION
          if (usb && agent_ready && !agent_config.llm.url.empty() && muted &&
              round_policy.phase() == RoundPhase::Standby && wifi_enabled &&
              has_networks() && !backend.busy() &&
              (!network_ready() || time(nullptr) < 1700000000)) {
            if (deferred_usb_ask.empty()) {
              deferred_usb_ask = r.args;
              usb_join_until = now() + 15000; // USB tool requests have their own Wi-Fi budget.
              usb_link = true;
              set_round_network(true);
            } else {
              printf("PIKOO_AGENT_REPLY {\"error\":\"unavailable\"}\n");
            }
            continue;
          }
#endif
          if (usb && (!agent_ready || agent_config.llm.url.empty() || !muted ||
                      awake || !network_ready() || time(nullptr) < 1700000000 ||
                      backend.busy())) {
            printf("PIKOO_AGENT_REPLY {\"error\":\"unavailable\"}\n");
            continue;
          }
          auto a = pikoo::parse(r.args);
          auto phrase = usb ? r.args : pikoo::text(a.get(), "text");
          if (!phrase.empty() && phrase.size() < 256) {
            auto history = pikoo::Json(cJSON_CreateArray(), cJSON_Delete);
            auto turn = pikoo::object();
            cJSON_AddStringToObject(turn.get(), "role", "user");
            auto content = cJSON_AddArrayToObject(turn.get(), "content");
            auto part = cJSON_CreateObject();
            cJSON_AddStringToObject(part, "type", "input_text");
            cJSON_AddStringToObject(part, "text", phrase.c_str());
            cJSON_AddItemToArray(content, part);
            cJSON_AddItemToArray(history.get(), turn.release());
            backend.start(std::string(usb ? "usb-agent-" : "usb-body-probe-") +
                              std::to_string(now()),
                          pikoo::json(history.get()), now());
          } else if (usb)
            printf("PIKOO_AGENT_REPLY {\"error\":\"invalid_input\"}\n");
        } else {
          auto result = execute_body(r.id, r.name, r.args, now());
          usb_body_reply(result);
        }
      }
    }
    tick_device_action(now());
    backend.tick(now());
#if PIKOO_CAMERA_COMPANION
    if (usb_link && deferred_usb_ask.empty() && !backend.busy()) {
      usb_link = false;
      if (round_policy.phase() == RoundPhase::Standby)
        set_round_network(false);
    }
#endif
    backend_token = backend.token();
    backend_scope = backend.scope();
    bool playing;
    {
      std::lock_guard<std::mutex> l(play_mutex);
      playing = playback.in_flight() &&
                ((local_audio_at && now() - local_audio_at < 2000) ||
                 board::output_level() > .003f);
    }
    if (!continuous_audio && session.ready && !playing &&
        session.state == State::Speaking) {
      session.state = State::Listening;
    }
    if (active) {
      observe_playback(now());
      agent.tick(now());
      memory_tick(now());
#if PIKOO_HAS_CAMERA
      tick_photo_voice(now(), playing);
#endif
#if PIKOO_CAMERA_COMPANION
      if (round_policy.phase() == RoundPhase::Chat) {
        const auto at = now();
        const bool speaking = pikoo::camera_companion::Inactivity::audible(
            playing, board::speaker_level(), agent.recent_output_text(at));
        const bool working = backend.busy() || agent.working();
        const bool input = agent.recent_input(at);
        bool pending_photo = false;
#if PIKOO_HAS_CAMERA
        pending_photo = photo_voice.defers_idle(
            photo_flow.stage() == PhotoStage::Sending, photo_answer.has_value());
#endif
        live_idle_blockers = unsigned(speaking) | (unsigned(working) << 1) |
                             (unsigned(input) << 2) | (unsigned(pending_photo) << 3);
        if (agent.farewell_due(at, playing))
          round_standby();
        else if (pending_photo)
          round_policy.camera_activity(at);
        else if (round_policy.idle_due(at, agent.last_addressed_at(), speaking,
                                       working, input)) {
          history.note(at, "idle_farewell", int(round_policy.quiet_ms(at)));
          round_retire(at);
        }
        live_quiet_ms = uint32_t(round_policy.quiet_ms(at));
      }
#else
      if (agent.sleep_due(now(), playing)) {
        end_socket();
        interaction.reset();
        next_retry = 0;
        session.stop();
      }
#endif
    }
    pikoo::runtime::session_us.record(esp_timer_get_time() - loop_start_us);
    publish_state();
#if PIKOO_DRIVER_JD9853
    static unsigned prior_indicators = ~0u;
    const unsigned indicators = (unsigned(visual_state.load()) << 4) |
                                (unsigned(uploading) << 3) |
                                (unsigned(network_ready()) << 2) |
#if PIKOO_HAS_SD
                                (unsigned(current_card() != 0) << 1) |
#endif
                                unsigned(usb_serial_jtag_is_connected());
    if (indicators != prior_indicators) {
      prior_indicators = indicators;
      signal_display();
    }
#endif
#if PIKOO_CAMERA_COMPANION
    wait_session();
#else
    vTaskDelay(pdMS_TO_TICKS(10));
#endif
  }
}
