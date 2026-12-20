// SPDX-License-Identifier: Apache-2.0
// Local display and LED feedback are independent of Live readiness.

#if PIKOO_HAS_DISPLAY
#if PIKOO_DRIVER_JD9853
// Static pages have only a dim deadline and explicit invalidations. An
// outstanding speech pulse or review gate may schedule one earlier redraw.
void park_page(unsigned refresh = 0, bool allow_dim = true) {
  const auto at = now();
  const auto due = dim_at.load();
  uint64_t wait = refresh ? refresh : portMAX_DELAY;
  if (allow_dim && due && !reduced_light)
    wait = std::min(wait, due > at ? due - at : uint64_t(1));
  panel_recovery.progress(PanelRecovery::Waiting);
  park(health.display,
       wait == portMAX_DELAY ? portMAX_DELAY : pdMS_TO_TICKS(wait));
}
#endif
void graphics_task(void *) {
  pikoo::eyes::Animator animator;
  while (true) {
    health.display.beat(now());
    auto started = now();
#if PIKOO_DRIVER_JD9853
    if (panel_recovery.start()) {
      PowerManager::Lease panel(power,PowerManager::Display);
      panel_health=Health::Recovering;
      bool ok=true;
#if PIKOO_HAS_TOUCH
      ok=board::module_ack();
#endif
      ok=ok && board::lcd147::recover_panel();
      // Publish the fresh pulse *before* Restored. Session can preempt here
      // and must not run the previous frame's expired watchdog on a new panel.
      health.display.beat(now());
      panel_recovery.finish(ok);
      signal_session();
      park(health.display);
      continue;
    }
    if (!display_ready && panel_recovery.state==PanelRecovery::Fault) {
      park(health.display);
      continue;
    }
    panel_recovery.progress(PanelRecovery::Running);
#endif
    auto state = visual_state.load();
#if PIKOO_HAS_CAMERA
    pikoo::camera::preview(photo_screen_ready() && board::lcd147::screen_visible() &&
                          photo_snapshot().stage == PhotoStage::Preview &&
                          started >= display_pause_until.load());
#endif
#if PIKOO_CAMERA_COMPANION
#if PIKOO_DRIVER_JD9853
    bool stationary = false;
#if PIKOO_HAS_CAMERA
    const auto stage = photo_snapshot().stage;
    stationary = stage == PhotoStage::Review || stage == PhotoStage::Answer;
#endif
#if PIKOO_LIBRARY
    stationary |= shelf_open.load();
#endif
    const auto dim_deadline = dim_at.load();
    const bool dim_now = stationary && dim_deadline && started >= dim_deadline;
    // Close the gate before dimming. Re-arm only after the lamp recovers.
    if (dim_now)
      reduced_light = true;
#endif
    const bool standby =
        !display_enabled || screen_sleep ||
        (round_policy.phase() == RoundPhase::Standby &&
#if PIKOO_DRIVER_JD9853
#if PIKOO_WIFI_SETUP
         !wifi_setup &&
#endif
         !calibrate_until &&
         board::lcd147::demo() == board::lcd147::Screen::Status &&
#endif
         started >= camera_button_feedback_until.load() &&
         started >= camera_hint_until.load()
#if PIKOO_HAS_CAMERA
         && !camera_active
#endif
#if PIKOO_LIBRARY
         && !shelf_open
#endif
        );
#if PIKOO_DRIVER_JD9853
    if (display_ready) {
      PowerManager::Lease panel(power, PowerManager::Display);
      board::lcd147::suspend(standby);
      board::lcd147::dim(dim_now);
      if (!dim_now && reduced_light && board::lcd147::transfer_healthy()) {
        review_after = now() + 600;
        reduced_light = false;
      }
      if (!board::lcd147::transfer_healthy()) display_fault();
    }
#else
    if (display_ready)
      board::display_enable(!standby && display_enabled);
#endif
    if (standby) {
#if PIKOO_HAS_CAMERA
      camera_preview = false;
#endif
#if PIKOO_DRIVER_JD9853
      panel_recovery.progress(PanelRecovery::Sleeping);
#endif
      park(health.display);
      continue;
    }
#endif
    // USB-only A/B diagnosis; automatically recover animation after two
    // minutes. Does not change audio, model, volume or persistent
    // configuration.
    if (const auto until = display_pause_until.load(); started < until) {
#if PIKOO_HAS_CAMERA
      camera_preview = false;
#endif
      park(health.display, pdMS_TO_TICKS(until - started));
      continue;
    }
    pikoo::eyes::Input input{};
    input.state = pikoo::eye_state(state);
    if (!voice_connected &&
        (state == State::Listening || state == State::Thinking ||
         state == State::Speaking))
      input.state = pikoo::eyes::State::Offline;
    input.time_ms = started;
    input.level =
        std::min(1.f, (state == State::Speaking ? board::output_level()
                                                : board::microphone_level()) *
                          8);
    const char *label = "";
    if (!config_ready) {
      input.state = pikoo::eyes::State::Boot;
      label = "USB SETUP";
    } else if (local_wake_test())
      label = state == State::Muted ? "TEST MIC OFF" : "WAKE TEST";
    else if (state == State::Muted)
      label = "MIC OFF";
    else if (state == State::Offline)
      label = "OFFLINE";
    else if (state == State::Connecting)
      label = "CONNECTING";
    else if (state == State::AuthError)
      label = "CHECK CONFIG";
    pikoo::eyes::Pose pose;
    {
      std::lock_guard<std::mutex> lock(body_mutex);
      body.input(input, started);
      pose = animator.update(input);
      body.pose(pose, started);
    }
    if (PIKOO_VIEW_STATUS && !*label) {
      if (!network_ready())
        label = "OFFLINE";
      else if (state == State::Speaking)
        label = "SPEAKING";
      else if (state == State::Thinking || (voice_connected && backend_scope.load() != 0))
        label = "THINKING";
      else if (state == State::Listening)
        label = "LISTENING";
      else
        label = "READY";
    }
    if (display_ready && display_enabled) {
#if PIKOO_VIEW_STATUS
#if PIKOO_CAMERA_COMPANION
      if (started < camera_hint_until.load())
        label = "HOLD CAMERA KEY";
      else if (started < camera_button_feedback_until.load())
        label = "CAMERA NOT READY";
      else if (round_policy.phase() == RoundPhase::Farewell)
        label = "SEE YOU SOON";
      else if (!strcmp(label, "READY") && !PIKOO_HAS_CAMERA)
        label = "NO CAMERA";
#endif
      board::lcd147::Scene scene{agent_config.name, label, network_ready(),
                                usb_serial_jtag_is_connected()};
      const auto draw_panel = [](const board::lcd147::Scene &frame) {
        PowerManager::Lease panel(power, PowerManager::Display);
        panel_recovery.progress(PanelRecovery::Dma);
        const bool ok=board::lcd147::draw(frame);
        if (ok) panel_recovery.frame();
        else panel_recovery.progress(PanelRecovery::Waiting);
        return ok;
      };
      scene.strip_done = [] { health.display.beat(now()); };
      scene.level = input.level;
      scene.ui.pressed = pressed_control;
#if PIKOO_WIFI_SETUP
      if (wifi_setup && pikoo::wifi::setting_up()) {
        auto card = pikoo::wifi::setup_screen();
        if (card.name.empty()) continue;
        board::lcd147::SetupCode code;
        const std::string data = card.step ? "http://192.168.4.1/" :
            "WIFI:T:WPA;S:" + card.name + ";P:" + card.password + ";;";
        scene.screen = board::lcd147::Screen::WifiSetup;
        scene.agent = card.name;
        scene.status = card.password.c_str();
        scene.ui.target = card.step;
        scene.frame_id = 1 + card.step;
        if (card.step != 2 && code.encode(data))
          scene.setup_code = &code;
        if (!draw_panel(scene)) display_fault();
        park(health.display, pdMS_TO_TICKS(400));
        continue;
      }
#endif
      if (calibrate_until) {
        scene.screen = board::lcd147::Screen::Calibrate;
        scene.ui.target = calibration_target;
        if (!draw_panel(scene))
          display_fault();
        park(health.display, pdMS_TO_TICKS(1000));
        continue;
      }
      scene.microphone = uploading && board::microphone_active();
#if PIKOO_LIBRARY
      if (shelf_open) {
        auto page = shelf_copy();
        scene.screen = page.screen;
        scene.ui = page.ui;
        scene.ui.pressed = pressed_control;
        scene.answer = page.text;
        scene.buttons = page.buttons;
        scene.frame_id = uint64_t(page.revision) << 32;
#if PIKOO_HAS_CAMERA
        for (int i = 0; i < 4; i++)
          if (auto tile = page.tiles[i])
            scene.tiles[i] = {tile->pixels.get(), tile->width, tile->height,
                              tile->width};
        if (page.image)
          scene.frame = {page.image->pixels.get(), page.image->width,
                         page.image->height, page.image->width};
#endif
        bool shown = draw_panel(scene);
        if (!shown && !board::lcd147::transfer_healthy())
          display_fault();
        shelf_rendered(page.revision,
                       shown && board::lcd147::screen_visible() && module_seen);
        park_page(shown ? 0 : 150);
        continue;
      }
#endif
#if PIKOO_HAS_CAMERA
      const auto photo = photo_snapshot();
      auto image = photo.image;
      if (photo.stage == PhotoStage::Answer) {
        scene.ui.stored = photo_disk;
        scene.ui.remembered = photo_memory;
      }
      if (photo.stage == PhotoStage::Review || photo.stage == PhotoStage::Sending) {
        scene.screen = photo.stage == PhotoStage::Sending
                           ? board::lcd147::Screen::Sending : board::lcd147::Screen::Review;
        scene.status = photo.message;
        if (photo.stage == PhotoStage::Sending) {
          using board::lcd147::Transfer;
          const auto stage = vision_stage.load();
          scene.ui.transfer = stage == VisionStage::WaitingResult ||
                                      stage == VisionStage::Completed
                                  ? Transfer::Recognizing
                              : stage == VisionStage::Uploading
                                  ? Transfer::Uploading
                                  : Transfer::Connecting;
          if (scene.ui.transfer == Transfer::Uploading)
            scene.ui.percent = vision_percent;
        }
        if (photo.stage == PhotoStage::Review) {
          scene.fade = fully_lit(started) && review_ready(photo, started) ? 6 : 0;
        }
      } else if (photo.stage == PhotoStage::Answer) {
        scene.screen = board::lcd147::Screen::Answer;
        scene.ui.talking = state == State::Speaking && !reduced_light;
        scene.frame_id = photo.photo;
      } else if (photo.stage == PhotoStage::Capture) {
        scene.status = "CAPTURING";
      } else if (photo.stage == PhotoStage::Preview) {
#if PIKOO_LIVE_VIDEO
        scene.ui.talking=voice_connected && rtc_enabled && !muted;
        scene.ui.stored=photo_disk;
#endif
        image = pikoo::camera::latest(started);
        if (image)
          scene.screen = board::lcd147::Screen::Preview;
        else
          scene.status = "CAMERA STARTING";
      }
      if (image) {
        scene.frame = {image->pixels.get(), image->width, image->height, image->width,
                       image->wire_order};
        scene.frame_id = image->at;
      }
      const bool displayed = draw_panel(scene);
      static unsigned failed_frames = 0;
      if (displayed) failed_frames = 0;
      else if (!board::lcd147::transfer_healthy() || ++failed_frames >= 3) display_fault();
      const bool visible = displayed && module_seen && board::lcd147::screen_visible();
      {
        std::lock_guard<std::mutex> lock(photo_mutex);
        if (photo_display.revision == photo.revision) {
          if (!visible || !image || !scene.frame ||
              photo.stage != PhotoStage::Review) {
            photo_display.shown = 0;
            photo_display.rendered = 0;
          } else if (!photo_display.shown) {
            photo_display.rendered = photo.photo;
            photo_display.shown = now();
          }
          camera_preview =
              visible && scene.screen == board::lcd147::Screen::Preview;
          if (camera_preview && scene.frame_id != preview_frame_at.load()) {
#if PIKOO_LIVE_VIDEO
            if (voice_connected && !muted && !voice_exit && rtc_lens==photo.revision &&
                image && image->wire_order && image->width==224 && image->height==168)
              pikoo::live_media::offer_preview(photo.revision,
                  {reinterpret_cast<const uint8_t *>(image->pixels.get()),75264,448,224,168},image->at);
#endif
            ++preview_displayed;
            static uint64_t start = 0;
            static uint32_t frames = 0;
            if (!start || !preview_frame_at) {
              start = started;
              frames = 0;
              preview_fps_x10 = 0;
            } else if (++frames && started >= start + 1000) {
              preview_fps_x10 = uint32_t(frames * 10000ULL / (started - start));
              frames = 0;
              start = started;
            }
            preview_latency_ms = uint32_t(now() - scene.frame_id);
            const uint64_t done = esp_timer_get_time();
            preview_age_us = image && image->sensor_start_us && image->sensor_start_us <= done
                             ? uint32_t(done - image->sensor_start_us) : 0;
          }
          preview_frame_at = camera_preview ? scene.frame_id : 0;
        }
      }
      if (photo.stage == PhotoStage::Review ||
          photo.stage == PhotoStage::Answer ||
          photo.stage == PhotoStage::Sending) {
        unsigned refresh = !displayed ? 150 :
            (photo.stage == PhotoStage::Sending || scene.ui.talking) ? 120 : 0;
        if (photo.stage == PhotoStage::Review && !scene.fade && !reduced_light)
          refresh = 100;
        park_page(refresh, photo.stage != PhotoStage::Sending);
        continue;
      }
#else
      static unsigned failed_frames = 0;
      if (draw_panel(scene))
        failed_frames = 0;
      else if (!board::lcd147::transfer_healthy() || ++failed_frames >= 3) display_fault();
#endif
#else
      board::display_frame(pose, label);
#endif
    }
#if PIKOO_HAS_CAMERA
    if (!display_ready || !display_enabled)
      camera_preview = false;
    if (camera_preview) {
      // Consume the newest frame as soon as it is published. A bounded wait
      // keeps cancellation and screen changes responsive if the sensor stalls.
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(50));
      continue;
    }
#endif
    auto elapsed = now() - started;
    vTaskDelay(pdMS_TO_TICKS(elapsed < 50 ? 50 - elapsed : 1));
  }
}
#endif
#if PIKOO_HAS_RGB
void rgb_task(void *) {
  TickType_t next = xTaskGetTickCount();
  while (true) {
    board::rgb::Snapshot state;
    state.idle_percent=idle_percent;
    state.enabled = rgb_enabled;
    state.ready = rgb_ready;
#if PIKOO_DRIVER_JD9853
    state.screen_visible = display_ready && display_enabled &&
                           board::lcd147::screen_visible();
#elif PIKOO_HAS_DISPLAY
    state.screen_visible = display_ready && display_enabled && board::brightness() > 0;
#endif
    state.connecting = !muted && visual_state == State::Connecting;
    state.microphone = uploading && board::microphone_active();
    state.speaker = board::speaker_level();
    state.thinking = voice_connected && backend_scope.load() != 0;
#if PIKOO_HAS_CAMERA
    PhotoStage photo;
    {
      std::lock_guard<std::mutex> lock(photo_mutex);
      photo = photo_display.stage;
    }
    state.preview = preview_ready(now()) && state.screen_visible && camera_enabled;
    state.shutter_at = photo_shutter;
    if (photo == PhotoStage::Review)
      state.photo = board::rgb::PhotoStage::Review;
    else if (photo == PhotoStage::Sending && vision_token)
      state.photo = board::rgb::PhotoStage::Sending;
#endif
#if PIKOO_CAMERA_COMPANION
    if (round_policy.phase() == RoundPhase::Standby
#if PIKOO_HAS_CAMERA
        && (!camera_active || photo == PhotoStage::Review ||
            photo == PhotoStage::Answer)
#endif
        && !board::rgb::temporary_effect(now()))
      state.enabled = false;
#endif
    board::rgb::tick(state, now());
#if PIKOO_CAMERA_COMPANION
    if (!state.enabled && board::rgb::park()) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      next = xTaskGetTickCount();
      continue;
    }
#endif
    // Leave more scheduling room for preview while keeping ring feedback.
    const unsigned period = state.preview ? 2 * board::rgb::RefreshMs : board::rgb::RefreshMs;
    vTaskDelayUntil(&next, pdMS_TO_TICKS(period));
  }
}
void report_rgb() {
  const auto status = board::rgb::status();
  auto payload = pikoo::object();
  cJSON_AddStringToObject(payload.get(), "effect",
                          board::rgb::name(status.effect).data());
  cJSON_AddBoolToObject(payload.get(), "ready", rgb_ready);
  cJSON_AddBoolToObject(payload.get(), "enabled", rgb_enabled);
  cJSON_AddBoolToObject(payload.get(), "microphone", status.microphone);
  cJSON_AddBoolToObject(payload.get(), "preview", status.preview);
  cJSON_AddBoolToObject(payload.get(), "test", status.test);
  cJSON_AddNumberToObject(payload.get(), "writes", status.writes);
  cJSON_AddNumberToObject(payload.get(), "errors", status.errors);
  char pixels[6 * board::rgb::Pixels + 1]{};
  for (unsigned i = 0; i < status.frame.size(); ++i) {
    const auto &pixel = status.frame[i];
    std::snprintf(pixels + i * 6, 7, "%02x%02x%02x", unsigned(pixel.r),
                  unsigned(pixel.g), unsigned(pixel.b));
  }
  cJSON_AddStringToObject(payload.get(), "pixels", pixels);
  const auto wire = "PIKOO_RGB " + pikoo::json(payload.get()) + "\n";
  std::lock_guard<std::mutex> lock(usb_output_mutex);
  usb_serial_jtag_write_bytes(wire.data(), wire.size(), pdMS_TO_TICKS(100));
}
#endif
