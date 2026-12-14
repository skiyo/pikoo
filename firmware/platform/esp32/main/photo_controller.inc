// SPDX-License-Identifier: Apache-2.0
// Session-side photo lifecycle. Neither USB nor Agent calls can confirm a send.

#if PIKOO_HAS_CAMERA
void stop_vision() {
  vision_token = 0;
  vision_scope = 0;
  {
    std::lock_guard<std::mutex> lock(backend_mutex);
    if (vision_pending) {
      auto &pending = vision_pending->http;
      mbedtls_platform_zeroize(pending.body.data(), pending.body.size());
      mbedtls_platform_zeroize(pending.authorization.data(),
                               pending.authorization.size());
    }
    vision_pending.reset();
    vision_completed.reset();
  }
}

void reset_photo() {
  if (narration == Narration::Photo)
    narration = Narration::None;
  stop_vision();
  pikoo::camera::cancel();
  photo_flow.clear();
  photo_cold_start = false;
  photo_question.clear();
  photo_speech_at = 0;
  photo_shutter = 0;
  publish_photo();
}

bool photo_screen_ready() {
  return module_seen && board::lcd147::transfer_healthy() && !screen_sleep &&
         camera_enabled && camera_worker && display_ready && display_enabled &&
         board::brightness() > 0;
}

void resume_after_photo(uint64_t at) {
  const bool resume = !photo_cold_start && !muted && audio_enabled &&
                      agent_ready && !agent_config.live.url.empty();
  reset_photo();
  if (!resume)
    round_standby();
  else if (round_policy.phase() == RoundPhase::Chat && voice_connected)
    round_policy.listen(at);
  else
    round_connect(RoundPrompt::None, at);
}

void fail_photo_capture(uint64_t at) {
  resume_after_photo(at);
  camera_button_feedback_until = now() + 2200;
  rgb_failure();
}

void open_viewfinder(uint64_t at) {
  if (local_wake_test()) return;
  screen_sleep=false;
  camera_hint_until = camera_button_feedback_until = 0;
  if (!photo_screen_ready()) {
    camera_button_feedback_until = at + 2200;
    rgb_failure();
    return;
  }
  const auto stage = photo_flow.stage();
  if (stage == PhotoStage::Idle) {
    const auto phase = round_policy.phase();
    if (phase != RoundPhase::Standby && phase != RoundPhase::Chat &&
        phase != RoundPhase::Offline)
      return;
    photo_cold_start = phase != RoundPhase::Chat;
    if (photo_cold_start) {
      round_policy.pause_for_photo();
      gate_off();
      set_round_network(agent_ready && wifi_enabled);
    }
  } else if (stage == PhotoStage::Answer) {
    photo_cold_start = false;
    round_policy.pause_for_photo();
    end_socket();
    session.stop();
    photo_speech_at = 0;
    photo_question.clear();
  }
  pikoo::camera::cancel();
  board::lcd147::show_demo(board::lcd147::Screen::Status);
  photo_flow.preview(at);
  publish_photo();
}

void take_photo(uint64_t at) {
  if (!preview_ready(at) || !board::lcd147::screen_visible() ||
      !photo_flow.capture(0, at))
    return;
  if (round_policy.phase() == RoundPhase::Chat)
    photo_question = agent.recent_visual_question(at);
  round_policy.pause_for_photo();
  request_prompt(RoundPrompt::None);
  gate_off();
  board::silence();
  publish_photo();
  end_socket();
  session.stop();
  set_round_network(agent_ready && wifi_enabled);
  pikoo::camera::snap(photo_flow.photo());
}

void photo_error(uint64_t at, const char *message) {
  const auto request = photo_flow.request();
  if (!photo_flow.complete(request, false, at))
    return;
  stop_vision();
  rgb_failure();
  // Change the overlay without replacing the reviewed JPEG.
  publish_photo(photo_snapshot().image, message);
}

bool confirm_module() {
#if PIKOO_HAS_TOUCH
  if (module_seen && board::module_ack()) return true;
  display_fault();
#endif
  return false;
}
#if PIKOO_HAS_SD
uint32_t saving_photo = 0, saved_photo = 0;
void save_photo(uint32_t revision, uint64_t at) {
  auto shot = photo_snapshot();
  if (revision != shot.revision || shot.stage != PhotoStage::Review ||
      !shot.image || saving_photo == shot.photo || saved_photo == shot.photo ||
      !photo_screen_ready() || !photo_flow.matches(shot.photo) ||
      photo_flow.expired(at) ||
      !pikoo::camera_companion::confirmation_ready(shot.shown, at) ||
      !pikoo::camera_companion::review_evidence(
          confirm_module(), board::lcd147::transfer_healthy(),
          board::lcd147::screen_visible(), shot.rendered, shot.photo) ||
      keys_block_send || stop_request || voice_exit)
    return;
  MediaJob job(MediaJob::Photo);
  job.generation = current_card();
  job.image = shot.image;
  job.token = shot.photo;
  if (queue_file(std::move(job))) {
    saving_photo = shot.photo;
    publish_photo(shot.image, "SAVING");
  } else
    publish_photo(shot.image, "NO CARD");
}
#endif
void send_photo(uint32_t revision, uint64_t at) {
  const auto displayed = photo_flow.photo();
  const auto current = photo_snapshot();
  if (current.revision != revision || current.stage != PhotoStage::Review ||
      !current.image || keys_block_send || !photo_screen_ready() ||
      !pikoo::camera_companion::review_evidence(confirm_module(),
          board::lcd147::transfer_healthy(), board::lcd147::screen_visible(),
          current.rendered, displayed) ||
      !photo_flow.send(displayed, current.shown, at))
    return;
  if (!network_ready() || time(nullptr) < 1700000000) {
    photo_error(at, "OFFLINE");
    return;
  }
  if (!backend_handle || agent_config.llm.protocol != "openai_responses" ||
      agent_config.llm.url.empty()) {
    photo_error(at, "VISION UNAVAILABLE");
    return;
  }
  const auto &image = *current.image;
  const auto capacity = 4 * ((image.bytes + 2) / 3) + 1;
  std::string b64(capacity, '\0');
  size_t length = 0;
  if (mbedtls_base64_encode(reinterpret_cast<unsigned char *>(b64.data()),
                            b64.size(), &length, image.jpeg.get(), image.bytes)) {
    photo_error(at, "SEND FAILED");
    return;
  }
  auto request = pikoo::vision_request(agent_config, photo_flow.request(),
      at + 25000, photo_question, std::string_view(b64.data(), length));
  mbedtls_platform_zeroize(b64.data(), b64.size());
  if (!request.token || request.body.empty() || !photo_screen_ready() ||
      stop_request || voice_exit || !board::lcd147::screen_visible() ||
      photo_snapshot().revision != revision || !confirm_module()) {
    mbedtls_platform_zeroize(request.body.data(), request.body.size());
    mbedtls_platform_zeroize(request.authorization.data(), request.authorization.size());
    photo_error(at, "VISION UNAVAILABLE");
    return;
  }
  {
    std::lock_guard<std::mutex> lock(backend_mutex);
    vision_scope = request.scope;
    vision_token = request.token;
    vision_pending = VisionRequest{{photo_session, displayed, photo_flow.request()},
                                   std::move(request)};
  }
  ++photo_sends;
  photo_http_status = 0;
  publish_photo(current.image);
}

void tick_photo(uint64_t at, bool disconnected) {
  if ((!photo_screen_ready() || local_wake_test()) && photo_flow.stage() != PhotoStage::Idle) {
    resume_after_photo(at);
    return;
  }
  std::deque<PhotoEvent> events;
  {
    std::lock_guard<std::mutex> lock(photo_mutex);
    events.swap(photo_events);
  }
  for (const auto &event : events) {
    if (local_wake_test() || event.revision != photo_snapshot().revision || photo_flow.expired(at))
      continue;
    switch (event.action) {
    case PhotoAction::Hint:
      camera_hint_until = at + 1800;
      break;
    case PhotoAction::Open:
    case PhotoAction::Retake:
      open_viewfinder(at);
      break;
    case PhotoAction::Shutter:
      take_photo(at);
      break;
#if PIKOO_HAS_SD
    case PhotoAction::Save:
      save_photo(event.revision, at);
      break;
#endif
    case PhotoAction::Send:
      send_photo(event.revision, at);
      break;
    case PhotoAction::Cancel:
      if (photo_flow.stage() != PhotoStage::Idle) resume_after_photo(at);
      break;
    default: break;
    }
  }

  switch (photo_flow.stage()) {
  case PhotoStage::Preview:
    if (photo_flow.expired(at))
      resume_after_photo(at);
    else if (!camera_preview && photo_flow.deadline() <= at + 24000)
      fail_photo_capture(at);
    break;
  case PhotoStage::Capture: {
    auto result = pikoo::camera::take();
    if (photo_flow.expired(at) || (result.id && !result.image)) {
      fail_photo_capture(at);
    } else if (result.image && photo_flow.review(result.id, at)) {
      photo_shutter = at;
      if (audio_ready && audio_enabled && !muted)
        request_prompt(RoundPrompt::Shutter);
      ESP_LOGI("camera", "photo_ready id=%lu width=%u height=%u bytes=%u",
               (unsigned long)result.id, result.image->jpeg_width,
               result.image->jpeg_height, unsigned(result.image->bytes));
      publish_photo(std::move(result.image));
    }
    break;
  }
  case PhotoStage::Review:
    if (photo_flow.expired(at))
      resume_after_photo(at);
    break;
  case PhotoStage::Sending: {
    if (disconnected || !network_ready() || photo_flow.expired(at)) {
      photo_error(at, disconnected || !network_ready() ? "OFFLINE" : "SEND TIMEOUT");
      break;
    }
    std::optional<VisionResult> result;
    {
      std::lock_guard<std::mutex> lock(backend_mutex);
      result.swap(vision_completed);
    }
    if (!result || result->ticket.session != photo_session ||
        !photo_flow.matches(result->ticket.photo) ||
        result->ticket.request != photo_flow.request() ||
        result->http.token != result->ticket.request)
      break;
    photo_http_status = result->http.status;
    auto answer = pikoo::vision_answer(result->http);
    if (answer.empty()) {
      const int status = result->http.status;
      photo_error(at, status == 0 ? "VISION NETWORK" :
                      status == 401 || status == 403 ? "CHECK VISION AUTH" :
                      status == 429 ? "VISION BUSY" : "VISION FAILED");
    } else if (photo_flow.complete(result->ticket.request, true, at)) {
      stop_vision();
      photo_cold_start = false;
      publish_photo({}, "", std::move(answer));
      // Keep the answer visible while reconnecting with the capture gate shut.
      if (muted || !audio_enabled || agent_config.live.url.empty())
        photo_speech_at = at;
      else
        round_connect(RoundPrompt::None, at);
    }
    break;
  }
  case PhotoStage::Answer:
    if (photo_speech_at) {
      bool queued;
      {
        std::lock_guard<std::mutex> lock(play_mutex);
        queued = playback.queued() != 0;
      }
      if (narration_drained(at) && voice_connected) {
        reset_photo();
        start_listening();
      } else if (at >= photo_speech_at + 15000 && !queued) {
        // Without a complete playback, do not silently open the microphone.
        reset_photo();
        round_offline(at);
      }
    }
    break;
  case PhotoStage::Idle:
    break;
  }
}

bool speak_photo_on_ready() {
  if (photo_flow.stage() != PhotoStage::Answer)
    return false;
  round_policy.pause_for_photo();
  photo_speech_at = now();
  start_narration(Narration::Photo, photo_speech_at);
  return true;
}
#endif
