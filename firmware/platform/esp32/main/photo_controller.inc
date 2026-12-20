// SPDX-License-Identifier: Apache-2.0
// Session-side photo lifecycle. Neither USB nor Agent calls can confirm a send.

#if PIKOO_HAS_CAMERA
#if PIKOO_DRIVER_JD9853
// Even a low-priority FULL-sync Flash commit can stop both CPUs while
// their caches are unavailable. Keep the small observation in RAM until
// the current voice transport (including farewell) has shut down.
bool photo_write_idle() {
  return round_policy.phase() == RoundPhase::Standby && !active && !awake &&
         !voice_connected && !close_on_sender && !vision_radio && !wakes.pending();
}
#include "photo_archive.inc"
#endif
void stop_vision(VisionStage outcome) {
  {
    std::lock_guard<std::mutex> lock(vision_mutex);
    if (vision_completed && outcome != VisionStage::Completed) ++vision_stale;
    vision_token = 0;
    if (outcome!=VisionStage::Completed) vision_scope=0;
    vision_stage = outcome;
    vision_pending.reset();
    vision_completed.reset();
  }
  vision_radio = false;
  set_round_network(session_radio);
}

// Only a connection created for this shot belongs to the photo controller.
// An already open conversation is never torn down by a camera transition.
void cancel_preparation() {
  if (!photo_voice.preparing) return;
  photo_voice.preparing = false;
  if (round_policy.phase() == RoundPhase::Preparing ||
      round_policy.phase() == RoundPhase::Connecting) {
    round_standby();
    // This was a failed or cancelled preparation, not a user hangup.
    photo_voice.blocked = false;
  }
}

void clear_photo_speech(uint64_t at) {
  observation_allowed = 0;
  if (photo_voice.submitted && voice_connected && !net_down && !voice_exit &&
      !agent.recent_input(at) && !backend.busy() && !agent.working())
    agent.interrupt(at);
  ++selection_epoch;
  agent.clear_observation(voice_connected && !muted && !voice_exit &&
                          !stop_request);
}

void reset_photo() {
  if (photo_flow.stage() == PhotoStage::Sending) {
    ++vision_cancels;
    stop_vision(VisionStage::Cancelled);
  } else {
    vision_stage = VisionStage::Idle;
  }
  cancel_preparation();
  clear_photo_speech(now());
  photo_voice = {};
  photo_answer.reset();
  ++photo_session;
  pikoo::camera::cancel();
  photo_flow.clear();
#if PIKOO_DRIVER_JD9853
  current_record = {};
#endif
  photo_question.clear();
  photo_shutter = 0;
  publish_photo();
  if (round_policy.phase() == RoundPhase::Standby) {
    quiet_until = now() + 500;
    sync_capture();
  }
}

bool photo_screen_ready() {
  return module_seen && board::lcd147::transfer_healthy() && !screen_sleep &&
         camera_enabled && camera_worker && display_ready && display_enabled &&
         board::brightness() > 0;
}

void fail_photo_capture() {
  reset_photo();
#if PIKOO_LIBRARY
#if !PIKOO_LIVE_VIDEO
  if (module_seen && display_ready && touch_ready) shelf_request = true;
#endif
#endif
  camera_button_feedback_until = now() + 2200;
  rgb_failure();
}

void open_viewfinder(uint64_t at) {
  if (local_wake_test()) return;
  screen_sleep=false;
  camera_hint_until = camera_button_feedback_until = 0;
#if PIKOO_HAS_TOUCH
  // Only an explicit open can recover a lost touch link. A failed LCD
  // transfer, a missing boot-time panel or a dead worker stays isolated.
  if (photo_flow.stage() == PhotoStage::Idle && !module_seen &&
      display_ready && display_enabled && board::lcd147::transfer_healthy() &&
      board::module_ack()) {
    touch_ready = true;
    module_seen = true;
    panel_health = Health::Ready;
    history.note(at, "touch_recovered");
  }
#endif
  if (!photo_screen_ready()) {
#if PIKOO_LIBRARY && !PIKOO_LIVE_VIDEO
    if (module_seen && display_ready && touch_ready) shelf_request = true;
#endif
    camera_button_feedback_until = at + 2200;
    rgb_failure();
    return;
  }
  const auto stage = photo_flow.stage();
#if PIKOO_LIBRARY
  if (shelf_open) return;
#endif
  if (stage != PhotoStage::Idle && stage != PhotoStage::Review &&
      stage != PhotoStage::Answer) return;
  if (stage == PhotoStage::Idle) {
    // Bind an addressed question when opening, then retain it even through a
    // long composition. Only newer visual questions can replace it.
    photo_question = agent.recent_visual_question(at);
    question_since = agent.last_addressed_at();
    photo_voice = {};
  } else {
    cancel_preparation();
    clear_photo_speech(at);
    if (stage == PhotoStage::Answer) {
      photo_question.clear();
      question_since = agent.last_addressed_at();
    }
    photo_answer.reset();
    photo_voice.confirm(false);
    ++photo_session;
  }
  vision_stage = VisionStage::Idle;
  pikoo::camera::cancel();
  board::lcd147::show_demo(board::lcd147::Screen::Status);
  preview_opened_at = at;
  preview_first_ms = 0;
  photo_flow.preview(at);
#if PIKOO_DRIVER_JD9853
  current_record = {};
#endif
  publish_photo();
  if (round_policy.phase() == RoundPhase::Standby) {
    ++stream_epoch;
    wakes.reset();
    sync_capture();
  }
  history.note(at, "camera_preview");
}

#include "video_lens.inc"
void take_photo(uint64_t at) {
#if PIKOO_LIVE_VIDEO
  if (!video_requested || !voice_connected || !rtc_lens || muted || voice_exit ||
      lens_toggle || !share.sendable(share.permit()) || still_busy) return;
  if (!files_allowed || !current_card()) {
    check_media();
    photo_disk=Mark::Failed;
    rgb_failure();
    return;
  }
#endif
  if (!preview_ready(at) || !board::lcd147::screen_visible() ||
      !photo_flow.capture(0, at)) return;
#if PIKOO_LIVE_VIDEO
  share.pause_still(share.permit());
  rtc_lens=0;
  pikoo::live_media::allow_preview(0);
  still_card=current_card();
  photo_disk=Mark::Busy;
#endif
  publish_photo();
  history.note(at, "camera_capture", photo_flow.photo());
  pikoo::camera::snap(photo_flow.photo());
}

void photo_error(uint64_t at, const char *message) {
  const auto request = photo_flow.request();
  if (!photo_flow.complete(request, false, at))
    return;
  const bool cancelled = !strcmp(message, "CANCELLED");
  if (cancelled) ++vision_cancels;
  stop_vision(cancelled ? VisionStage::Cancelled : VisionStage::Failed);
  history.note(at, cancelled ? "vision_cancel" : "vision_failed", photo_http_status);
  cancel_preparation();
  if (!cancelled) rgb_failure();
  // Change the overlay without replacing the reviewed JPEG.
  publish_photo(photo_snapshot().image, message);
}

bool confirm_module() {
#if PIKOO_HAS_TOUCH
  if (module_seen && board::module_ack()) return true;
  // Fail this confirmation only. The input task handles sustained loss.
  history.note(now(), "photo_probe_failed");
#endif
  return false;
}
void send_photo(uint32_t revision, uint64_t at) {
#if PIKOO_DRIVER_JD9853
  if (!fully_lit(at))
    return;
#endif
#if PIKOO_LIVE_VIDEO
  if (video_requested || muted || active || current_record.disk!=Mark::Good ||
      !current_record.entry.file_id || current_record.entry.file_seal.empty() ||
      !current_record.card || current_record.card!=current_card()) return;
#endif
  const auto displayed = photo_flow.photo();
  const auto current = photo_snapshot();
  if (current.revision != revision || current.stage != PhotoStage::Review ||
      !current.image || keys_block_send || !photo_screen_ready() ||
      !pikoo::camera_companion::review_evidence(confirm_module(),
          board::lcd147::transfer_healthy(), board::lcd147::screen_visible(),
          current.rendered, displayed) ||
      !photo_flow.send(displayed, current.shown, at))
    return;
  photo_http_status = 0;
  vision_latency = vision_first_voice = 0;
  if (!vision_handle || agent_config.llm.protocol != "openai_responses" ||
      agent_config.llm.url.empty() || agent_config.llm.model.empty() ||
      !current.image->jpeg || !current.image->bytes ||
      current.image->bytes > pikoo::JpegBody::MaxBytes) {
    photo_error(at, "VISION UNAVAILABLE");
    return;
  }
  if (!wifi_enabled || !agent_ready || !has_networks() ||
      local_wake_test() || stop_request) {
    photo_error(at, "OFFLINE");
    return;
  }
#if PIKOO_DRIVER_JD9853
  current_record.learn = family.can_learn();
  current_record.policy = family.photo_policy();
#if PIKOO_HAS_SD
  if (current_record.disk == Mark::None)
    current_record.card = current_card();
#endif
#endif
  ++photo_sends;
  photo_confirmed_at = at;
  vision_percent = 0;
  vision_stage = VisionStage::WaitingNetwork;
  cancel_summary();
  vision_radio = true;
#if PIKOO_LIVE_VIDEO
  photo_voice.hangup();
#else
  const auto phase = round_policy.phase();
  photo_voice.blocked = false; // Each new local confirmation owns a new request.
  photo_voice.confirm((phase == RoundPhase::Standby || phase == RoundPhase::Offline) &&
                      !muted && !voice_exit && audio_enabled && audio_ready &&
                      !agent_config.live.url.empty());
  if (phase == RoundPhase::Chat && voice_connected) ++vision_reuse;
#endif
  publish_photo(current.image);
  history.note(at, "vision_confirm", photo_flow.request());
  set_round_network(session_radio);
}

void dispatch_vision(uint64_t at) {
  const auto current = photo_snapshot();
  if (!current.image || !photo_flow.matches(current.photo) || stop_request ||
      !photo_screen_ready() || !board::lcd147::screen_visible() || !confirm_module() ||
      !photo_flow.dispatch(at)) {
    photo_error(at, "SEND FAILED");
    return;
  }
  if (photo_voice.preparing && !voice_exit && !muted) {
    ++vision_connects;
    round_connect(RoundPrompt::None, at);
  }
  const auto id = photo_flow.request();
  {
    std::lock_guard<std::mutex> lock(vision_mutex);
    if (!vision_scope) vision_scope = (uint64_t{1} << 63) | id;
    vision_token = id;
    vision_stage = VisionStage::Queued;
    vision_pending = VisionRequest{{photo_session, current.photo, id, photo_question, {}},
                                   current.image, photo_confirmed_at, at, photo_flow.deadline()};
  }
  history.note(at, "vision_queued", id);
  xTaskNotifyGive(vision_handle);
}

// Cold start always uses a generated silence clock. Neither a successful
// handshake nor an accepted text update permits microphone upload.
bool speak_photo_on_ready() {
  if (!photo_voice.preparing) return false;
  round_policy.prepare_photo();
  narration = Narration::WaitingPhoto;
  session.state = State::Thinking;
  history.phase(now(), "photo_wait");
  return true;
}

void tick_photo_voice(uint64_t at, bool playing) {
  if (!photo_answer || photo_voice.blocked || !voice_connected || muted ||
      net_down || voice_exit || stop_request || overflow) return;
  const bool cold = photo_voice.preparing;
  if (round_policy.phase() != (cold ? RoundPhase::Preparing : RoundPhase::Chat)) return;
  if (photo_voice.restore_context) {
    photo_voice.restore_context = false;
    if (photo_flow.stage() == PhotoStage::Answer &&
        photo_answer->camera_session == photo_session &&
        photo_flow.matches(photo_answer->photo_id) && photo_answer->request_id) {
      observation_allowed = photo_answer->request_id;
      observation_control = true;
      const bool sent = agent.submit_observation(*photo_answer, false);
      observation_control = false;
      if (!sent) observation_allowed = 0;
      history.note(at, sent ? "vision_context_sent" : "vision_context_failed",
                   photo_answer->request_id);
    }
    return;
  }
  const auto speech = speech_at.load();
  const bool idle = !playing && !prompt_pending() && !backend.busy() &&
      !local_interrupt_gate && (!speech || at >= speech + 750) &&
      (!local_audio_at || at >= local_audio_at + 900) && agent.can_announce(at);
  if (photo_voice.can_offer(voice_connected, idle)) {
    if (cold) start_narration(Narration::Photo, at);
    ack_logged = false;
    observation_played = 0;
    observation_allowed = photo_answer->request_id;
    observation_control = true;
    const bool sent = agent.submit_observation(*photo_answer);
    observation_control = false;
    if (!sent) {
      observation_allowed = 0;
      history.note(at, "vision_enqueue_failed");
      photo_voice.offered = true;
      cancel_preparation();
      return;
    }
    photo_voice.offer(at, connection_epoch);
    history.note(at, "vision_offered", photo_answer->request_id);
  }
  if (!photo_voice.submitted) {
    // A local or provider interruption can invalidate an offered observation
    // before playback. A silent preconnection must never be stranded here.
    if (cold && photo_voice.offered) {
      history.note(at, "vision_interrupted");
      cancel_preparation();
    }
    return;
  }
  if (agent.observation_accepted() && !ack_logged) {
    history.note(at, "vision_accepted", photo_answer->request_id);
    ack_logged = true;
  }
  if (observation_played == photo_answer->request_id &&
      photo_voice.observe(at, connection_epoch, agent.observation_accepted())) {
    vision_first_voice = uint32_t(at - photo_confirmed_at);
    history.note(at, "vision_audio_ms", vision_first_voice);
  }
  if (photo_voice.drained(connection_epoch, cold ? narration_drained(at) :
                          (!playing && at >= local_audio_at + 900))) {
    observation_allowed = 0;
    history.note(at, "vision_drained", int(at - photo_voice.first_voice));
    photo_voice.submitted = 0;
    photo_voice.preparing = false;
    round_policy.camera_activity(at);
#if PIKOO_LIVE_VIDEO
    if (cold) round_standby();
#else
    if (cold) start_listening();
#endif
  } else if (photo_voice.timed_out(at) || agent.observation_failed()) {
    observation_allowed = 0;
    const char *failure = agent.observation_failed() ? "vision_live_error" :
        photo_voice.first_voice ? "vision_drain_timeout" :
        agent.observation_accepted() ? "vision_audio_timeout" : "vision_ack_timeout";
    if (photo_voice.first_voice) {
      size_t pending;
      {
        std::lock_guard<std::mutex> lock(play_mutex);
        pending = playback.in_flight();
      }
      history.note(at, "vision_pending_pcm", int(pending));
      history.note(at, "vision_quiet_ms", local_audio_at && at >= local_audio_at
                     ? int(at - local_audio_at) : -1);
    }
    history.note(at, failure, int(at - photo_voice.submitted));
    if (cold) history.finish(at, failure);
    photo_voice.submitted = 0;
    cancel_preparation();
  }
}

void tick_photo(uint64_t at, bool disconnected) {
#if PIKOO_LIVE_VIDEO
  const auto page=photo_flow.stage();
  if (page==PhotoStage::Answer || page==PhotoStage::Review) {
    if (!current_record.card || current_record.card!=current_card() ||
        (review_until && at>=review_until && !active)) { reset_photo(); return; }
    if (!review_until) review_until=at+60000;
  } else review_until=0;
  if (page==PhotoStage::Sending && current_record.card!=current_card()) {
    reset_photo();
    return;
  }
#endif
  // A completed, confirmed observation belongs to the current Live
  // conversation. Losing the display must not hang up mid-syllable. Before
  // completion the display remains mandatory, including for every retry.
  static uint64_t recover_until = 0;
  if (!panel_recovery.pending()) recover_until=0;
  else if (!local_wake_test()) {
    // A real panel fault revokes the send. Keep the JPEG for a fresh
    // review after recovery, never retry an interrupted upload by itself.
    if (photo_flow.stage() == PhotoStage::Sending)
      photo_error(at, "DISPLAY FAILED");
    if (photo_flow.stage() == PhotoStage::Review || photo_flow.stage() == PhotoStage::Preview) {
      if (!recover_until) recover_until = at + 1500;
      if (at < recover_until) return;
    }
  }
  const bool speaking_answer = photo_flow.stage() == PhotoStage::Answer &&
      photo_answer && voice_connected && !photo_voice.blocked && !disconnected &&
      !muted && !voice_exit && !stop_request;
  if (photo_flow.stage() != PhotoStage::Idle &&
      (local_wake_test() || (!photo_screen_ready() && !speaking_answer))) {
    reset_photo();
    return;
  }
  if ((photo_flow.stage() == PhotoStage::Preview || photo_flow.stage() == PhotoStage::Review) &&
      agent.last_addressed_at() > question_since) {
    auto question = agent.recent_visual_question(at);
    if (!question.empty()) {
      photo_question = std::move(question);
      question_since = agent.last_addressed_at();
    }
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
#if PIKOO_LIBRARY
    case PhotoAction::Library:
#if PIKOO_LIVE_VIDEO
      if (!video_requested && !active && photo_flow.stage()!=PhotoStage::Sending) {
#else
      if (photo_flow.stage() == PhotoStage::Preview) {
#endif
        reset_photo();
        shelf_request = true;
      }
      break;
#endif
    case PhotoAction::Open:
    case PhotoAction::Retake:
#if PIKOO_LIVE_VIDEO
      if (photo_flow.stage()==PhotoStage::Answer && photo_answer &&
          !active && !muted && !close_on_sender && !voice_exit && !stop_request &&
          round_policy.phase()==RoundPhase::Standby) {
        photo_voice={};
        photo_voice.confirm(true);
        photo_confirmed_at=at;
        round_connect(RoundPrompt::None,at);
      }
#else
      open_viewfinder(at);
#endif
      break;
    case PhotoAction::Shutter:
      take_photo(at);
      break;
    case PhotoAction::Send:
      send_photo(event.revision, at);
      break;
    case PhotoAction::Cancel:
      if (photo_flow.stage() != PhotoStage::Idle) reset_photo();
      break;
    case PhotoAction::StopSending:
      if (photo_flow.stage() == PhotoStage::Sending) photo_error(at, "CANCELLED");
      break;
    default: break;
    }
  }

  switch (photo_flow.stage()) {
  case PhotoStage::Preview:
    if (preview_opened_at && preview_ready(at)) {
      preview_first_ms = uint32_t(at - preview_opened_at);
      preview_opened_at = 0;
      history.note(at, "camera_first_ms", preview_first_ms);
    }
    if (photo_flow.preview_stalled(at, preview_ready(at),
                                   pikoo::camera::preview_retrying())) {
      history.note(at, "preview_stalled");
      fail_photo_capture();
    }
    break;
  case PhotoStage::Capture: {
    auto result = pikoo::camera::take();
    if (result.id && !photo_flow.matches(result.id)) break;
    if (photo_flow.expired(at) || (result.id && !result.image)) {
      fail_photo_capture();
    } else if (result.image && photo_flow.review(result.id, at)) {
#if PIKOO_LIVE_VIDEO
      const auto ticket=share.permit();
      MediaJob job(MediaJob::Photo);
      job.token=result.id;
      job.generation=still_card;
      job.image=std::move(result.image);
      if (still_card && files_allowed && still_card==current_card() && job.image->jpeg &&
          queue_file(std::move(job))) {
        still_busy=result.id;
        history.note(at,"still_queued",result.id);
      } else { photo_disk=Mark::Failed; rgb_failure(); }
      still_card=0;
      if (voice_connected && !muted && !voice_exit && !lens_toggle &&
          share.resume_still(ticket)) {
        photo_flow.preview(at);
        preview_since=preview_opened_at=at;
        publish_photo();
      } else reset_photo();
#else
#if PIKOO_HAS_SD
      check_media();
#endif
#if PIKOO_DRIVER_JD9853
      begin_record(result.id, at);
#endif
      photo_shutter = at;
      history.note(at, "camera_review", result.id);
      ESP_LOGI("camera", "photo_ready id=%lu width=%u height=%u bytes=%u",
               (unsigned long)result.id, result.image->jpeg_width,
               result.image->jpeg_height, unsigned(result.image->bytes));
      publish_photo(std::move(result.image));
#endif
    }
    break;
  }
  case PhotoStage::Sending: {
    const bool waiting = vision_stage == VisionStage::WaitingNetwork;
    if (disconnected || !wifi_enabled || (!waiting && !network_ready())) {
      photo_error(at, "OFFLINE");
      break;
    }
    if (photo_flow.expired(at)) {
      photo_error(at, waiting ? "OFFLINE" :
                      vision_stage == VisionStage::Queued ? "NO MEMORY" : "SEND TIMEOUT");
      break;
    }
    if (waiting) {
      if (network_ready() && time(nullptr) >= 1700000000) dispatch_vision(at);
      break;
    }
    std::optional<pikoo::VisionResult> result;
    {
      std::lock_guard<std::mutex> lock(vision_mutex);
      result.swap(vision_completed);
    }
    if (!result) break;
    if (result->camera_session != photo_session || !photo_flow.matches(result->photo_id) ||
        result->request_id != photo_flow.request() || vision_token != result->request_id) {
      ++vision_stale;
      break;
    }
    photo_http_status = result->http_status;
    vision_latency = result->elapsed_ms;
    if (result->observation.empty()) {
      const auto status = result->http_status;
      photo_error(at, status == 0 ? "VISION NETWORK" :
                      status == 401 || status == 403 ? "CHECK VISION AUTH" :
                      status == 429 ? "VISION BUSY" : "VISION FAILED");
    } else if (photo_flow.complete(result->request_id, true, at)) {
      history.note(at, "vision_result_ms", result->elapsed_ms);
      stop_vision(VisionStage::Completed);
      photo_answer = std::move(result);
      auto shot = photo_snapshot();
#if PIKOO_DRIVER_JD9853
      archive_observation(shot, photo_answer->details, at);
#endif
      auto display = std::make_shared<pikoo::camera::Image>(*shot.image);
      display->jpeg.reset();
      display->bytes = 0;
      publish_photo(std::move(display));
    }
    break;
  }
  case PhotoStage::Answer:
  case PhotoStage::Review:
  case PhotoStage::Idle:
    break;
  }
}
#endif
