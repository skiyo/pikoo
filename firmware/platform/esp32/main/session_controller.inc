// SPDX-License-Identifier: Apache-2.0
// Single writer for session transitions, Agent dispatch and error handling.

#if PIKOO_CAMERA_COMPANION
void conversation_press(uint64_t at, Wake cause) {
#if PIKOO_HAS_CAMERA
  const auto stage = photo_flow.stage();
  if (stage == PhotoStage::Review || stage == PhotoStage::Sending ||
      stage == PhotoStage::Capture) {
    resume_after_photo(at);
    return;
  }
  if (stage == PhotoStage::Preview && round_policy.phase() == RoundPhase::Photo) {
    if (!muted && audio_enabled && agent_ready) {
      photo_cold_start = false;
      round_connect(RoundPrompt::Ringback, at, cause);
    }
    return;
  }
  if (stage == PhotoStage::Answer && voice_connected)
    reset_photo();
#endif
  switch (round_policy.phase()) {
  case RoundPhase::Standby:
  case RoundPhase::Offline:
    if (!muted && audio_enabled && agent_ready)
      round_connect(RoundPrompt::Ringback, at, cause);
    else
      rgb_failure();
    break;
  case RoundPhase::Connecting:
  case RoundPhase::Connected:
    history.finish(at, "K2_cancel");
    round_standby();
    break;
  case RoundPhase::Chat:
  case RoundPhase::Photo:
  case RoundPhase::Greeting:
  case RoundPhase::Farewell:
    if (voice_connected && !muted && !net_down && !overflow) {
      if (round_policy.phase() == RoundPhase::Greeting && !round_policy.received()) {
        history.finish(at, "K2_cancel");
        round_standby();
        break;
      }
      if (round_policy.phase() != RoundPhase::Chat || session.state == State::Speaking ||
          (local_audio_at && at >= local_audio_at && at - local_audio_at < 900) ||
          board::speaker_level() > .003f || backend.busy() || agent.working())
        agent.interrupt(at);
      start_listening();
    }
    break;
  default: break;
  }
}
#endif
void session_task(void *) {
  uint32_t usb_memory_counter = 0;
#if PIKOO_CAMERA_COMPANION
  std::string deferred_usb_ask;
  uint64_t usb_join_until = 0;
  bool usb_link = false;
  if (journal.automatic && !muted && audio_ready && audio_enabled)
    round_connect(RoundPrompt::Ringback, now(), {Source::Power, stream_epoch, now()});
  else
    round_standby();
#endif
  while (true) {
    ++session_steps;
    const auto check_at = now();
    health.session.beat(check_at);
    family.expire(check_at);
#if PIKOO_HAS_SD
    if (!backend.busy() || backend.token() != writing_token)
      writing_token = 0;
    media_tick();
#endif
    if (family_ready && !active && !awake)
      pikoo::compact_when_idle();
    if (active && voice_connected && !net_down) {
      if (const auto reason = health.voice_stall(check_at)) {
        history.finish(check_at, reason);
        uploading = false;
        net_down = true;
      }
    }
#if PIKOO_HAS_DISPLAY
    if (display_ready && health.display.late(check_at, 2500)) {
      // Do not try to acquire locks owned by a stuck display task.
      display_ready = module_seen = touch_ready = false;
      panel_health = Health::Fault;
      health.fail(TaskHealth::Display);
      history.note(check_at, "display_stall");
    }
#endif
#if PIKOO_HAS_CAMERA
    if (camera_worker && (photo_flow.stage() == PhotoStage::Capture ||
                          photo_flow.stage() == PhotoStage::Preview) &&
        !pikoo::camera::progressing(check_at)) {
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
      uploading = true;
    const bool stopping = stop_request.exchange(false);
    if (stopping) {
      wakes.reset();
#if PIKOO_CAMERA_COMPANION
      if (!deferred_usb_ask.empty())
        printf("PIKOO_AGENT_REPLY {\"error\":\"unavailable\"}\n");
      deferred_usb_ask.clear();
      usb_link = false;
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
    if (voice_exit.exchange(false)) {
      wakes.reset();
      cancel_request = false;
      const bool ending = round_policy.phase() != RoundPhase::Standby;
      history.finish(now(), "K2_exit");
      cancel_backend();
      round_standby();
      if (ending) {
        if (agent_ready)
          family.clear_context();
        if (audio_ready && audio_enabled && !muted)
          request_prompt(RoundPrompt::End);
      }
    } else if (const auto wake = wakes.take(stream_epoch, now(), stopping || muted || stop_request ||
                                            local_wake_test())) {
#if PIKOO_LIBRARY
      if (shelf_open) {
        close_library();
        round_standby();
      } else
#endif
          if (wake.source == Source::K2)
        conversation_press(now(), wake);
      else if (round_policy.phase() == RoundPhase::Standby &&
               (wake.source != Source::Keyword || local_wake_capture()))
        round_connect(RoundPrompt::Ringback, now(), wake);
    }
#if PIKOO_HAS_CAMERA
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
                                   network_ready() && time(nullptr) >= 1700000000,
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
      const bool photo_controls = photo_screen_ready();
#else
      constexpr bool photo_controls = false;
#endif
      start_control = true;
      agent.start(now(), interaction.greeting_pending(),
                  agent_config.audio_rate, photo_controls
#if PIKOO_HAS_CAMERA
                  ,
                  photo_snapshot().answer
#else
                  ,
                  {}
#endif
#if PIKOO_LIBRARY
                  ,
                  reader_pending()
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
    {
      std::deque<std::string> receipts;
      {
        std::lock_guard<std::mutex> lock(out_mutex);
        receipts.swap(outgoing);
      }
      for (auto &s : receipts) {
        auto r = cJSON_Parse(s.c_str());
        if (r) {
          cJSON_Delete(r);
          session.last_activity = now();
        }
      }
    }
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
            printf("PIKOO_AGENT_MEMORY %s\n",family.maintenance(r.args).c_str());
          else printf("PIKOO_AGENT_MEMORY {\"error\":\"unavailable\"}\n");
        } else if (r.name == "usb_memory") {
          if (family_ready && muted && !awake) {
            auto id = "usb-" + std::to_string(boot_id) + "-" +
                      std::to_string(++usb_memory_counter);
            auto req=pikoo::parse(r.args);
            auto tool=pikoo::text(req.get(),"tool");
            auto result = tool.rfind("memory_", 0) == 0
                              ? family.call(id, tool, r.args)
                              : R"({"error":"unknown_tool"})";
            printf("PIKOO_AGENT_MEMORY %s\n", result.c_str());
          } else
            printf("PIKOO_AGENT_MEMORY {\"error\":\"unavailable\"}\n");
        } else if (r.name == "body_probe" || r.name == "usb_ask") {
          if (local_wake_test() || !backend_handle) continue;
          bool usb = r.name == "usb_ask";
#if PIKOO_CAMERA_COMPANION
          if (usb && agent_ready && !agent_config.llm.url.empty() && muted &&
              round_policy.phase() == RoundPhase::Standby && wifi_enabled &&
              !agent_config.ssid.empty() && !backend.busy() &&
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
#if PIKOO_CAMERA_COMPANION
      if (round_policy.phase() == RoundPhase::Chat) {
        const auto at = now();
        if (agent.farewell_due(at, playing))
          round_standby();
#if PIKOO_HAS_CAMERA
        else if (photo_flow.stage() == PhotoStage::Preview)
          round_policy.listen(at);
#endif
        else if (round_policy.idle_due(at, agent.last_addressed_at(), playing,
                                      backend.busy() || agent.working(),
                                      agent.recent_input(at)))
          round_retire(at);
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
    publish_state();
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
