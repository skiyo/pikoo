// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
// Session task only. Neither the LLM nor USB can post physical photo events.

bool screen_lit() {
#if PIKOO_DRIVER_JD9853
  return module_seen && display_enabled && display_ready && board::lcd147::screen_visible();
#else
  return display_enabled && display_ready && !screen_sleep &&
         board::brightness() > 0;
#endif
}
std::string device_status() {
  auto r = pikoo::parse(execute_body("", "body_get_state", "{}", now()));
  if (volume_plugin.state() != PluginState::Ready) {
    cJSON_DeleteItemFromObject(r.get(), "gain_db");
    cJSON_DeleteItemFromObject(r.get(), "volume_percent");
  } else
    cJSON_AddNumberToObject(r.get(), "max_volume_db",
                            agent_config.max_volume_db);
  if (!display_ready || !display_enabled)
    cJSON_DeleteItemFromObject(r.get(), "brightness_percent");
  cJSON_AddBoolToObject(r.get(), "screen_visible", screen_lit());
  cJSON_AddBoolToObject(r.get(), "network", network_ready());
  cJSON_AddBoolToObject(r.get(), "live", voice_connected);
  cJSON_AddStringToObject(r.get(), "microphone",
                          muted || !audio_ready || !audio_enabled   ? "off"
                          : uploading && board::microphone_active() ? "live"
                          : local_wake_capture() && board::microphone_active()
                              ? "local_wake"
                              : "off");
  cJSON_AddBoolToObject(r.get(), "wake_available",
                        wake_enabled && wake_ready && audio_enabled && !muted);
  cJSON_AddBoolToObject(r.get(), "card_mounted", sd_ready && sd_enabled);
#if PIKOO_HAS_WIFI
  if (network_ready())
    cJSON_AddNumberToObject(r.get(), "rssi_dbm", pikoo::wifi::rssi());
#endif
#if PIKOO_HAS_SD
  if (sd_ready && sd_enabled)
    cJSON_AddNumberToObject(r.get(), "card_bytes", sd_bytes.load());
#endif
#if PIKOO_HAS_CAMERA
  const char *stages[] = {"idle",   "opening", "capturing",
                          "review", "sending", "answer"};
  cJSON_AddStringToObject(
      r.get(), "camera",
      preview_ready(now()) ? "preview" : stages[unsigned(photo_flow.stage())]);
  cJSON_AddBoolToObject(r.get(), "local_preview_only", true);
#endif
#if PIKOO_VIEW_STATUS
  cJSON_AddItemToObject(r.get(), "resolution",
                        pikoo::parse("[320,172]").release());
#endif
  return pikoo::json(r.get());
}

struct DeviceAction {
  pikoo::ToolTask ticket;
  std::string capability, action;
  uint64_t stable = 0;
  bool started = false;
  uint32_t shot = 0;
} pending_action;

void tick_device_action(uint64_t at) {
  auto &op = pending_action;
  if (!op.ticket.session)
    return;
  auto done = [&](const char *failure, const char *state = "") {
    auto t = op.ticket;
    auto result = pikoo::object();
    cJSON_AddBoolToObject(result.get(), "ok", !failure);
    cJSON_AddBoolToObject(result.get(), "applied", !failure);
    cJSON_AddStringToObject(result.get(), "capability", op.capability.c_str());
    cJSON_AddStringToObject(result.get(), "action", op.action.c_str());
    if (failure)
      cJSON_AddStringToObject(result.get(), "error", failure);
    if (*state)
      cJSON_AddStringToObject(result.get(), "state", state);
    if (op.capability == "camera")
      cJSON_AddBoolToObject(result.get(), "frame_ready",
                            !strcmp(state, "preview"));
    op = {};
    pikoo::complete_tool(backend, t, pikoo::json(result.get()), at);
  };
  if (!op.ticket.active(backend) || at >= op.ticket.deadline || stop_request ||
      !display_ready || !display_enabled || !network_ready()) {
    // Losing a delegation or the network cannot close local media.
    return done(at >= op.ticket.deadline ? "timeout" : "cancelled");
  }
  if (op.capability == "display") {
    if (op.action != "on" && op.action != "off")
      return done("invalid_arguments");
    const bool on = op.action == "on";
    if (!op.started) {
#if PIKOO_HAS_CAMERA
      if (!on && camera_active) return done("busy");
#endif
      screen_sleep = !on;
#if !PIKOO_CAMERA_COMPANION
      board::display_enable(on);
#endif
      op.started = true;
    }
    if (screen_lit() == on)
      done(nullptr, on ? "on" : "off");
    return;
  }
#if PIKOO_HAS_CAMERA
  if (op.action == "status") {
    auto t = op.ticket;
    op = {};
    pikoo::complete_tool(backend, t, device_status(), at);
    return;
  }
  if (!camera_enabled || !camera_worker || !voice_connected || muted ||
      round_policy.phase() != RoundPhase::Chat || voice_exit)
    return done("unavailable");
  auto stage = photo_flow.stage();
  if (op.action == "capture" && op.started && op.shot) {
    if (!photo_flow.matches(op.shot)) return done("cancelled");
    if (stage == PhotoStage::Capture) return;
    if (stage == PhotoStage::Review && photo_snapshot().rendered == op.shot)
      return done(nullptr, "review");
    if (stage == PhotoStage::Review) return;
    return done("cancelled");
  }
  if (stage != PhotoStage::Idle && stage != PhotoStage::Preview)
    return done("busy");
  if (op.action == "close") {
    if (!op.started && stage == PhotoStage::Preview)
      reset_photo();
    op.started = true;
    if (!camera_preview)
      done(nullptr, "closed");
    return;
  }
  if (op.action != "capture" && op.action != "open")
    return done("permission_denied");
  if (!op.started) {
    screen_sleep = false;
    if (stage == PhotoStage::Idle)
      open_viewfinder(at);
    op.started = true;
    return;
  }
  if (stage != PhotoStage::Preview)
    return done("unavailable");
  if (!preview_ready(at) || !screen_lit()) {
    op.stable = 0;
    return;
  }
  if (op.action == "open")
    return done(nullptr, "preview");
  if (!op.stable)
    op.stable = at;
  if (at - op.stable < 250 || voice_exit || wakes.pending())
    return;
  // Complete this tool only after the matching JPEG reaches the panel.
  // Further consent is local and never blocks an Agent delegation.
  take_photo(at);
  op.shot = photo_flow.photo();
  if (!op.shot) return done("unavailable");
  op.ticket.deadline = std::min(backend.deadline(), photo_flow.deadline() + 500);
#else
  done("unavailable");
#endif
}

// Only board bindings live here. The same catalog runs on the host.
void trace_body_result(const char *name, const std::string &result, bool delivered) {
  ESP_LOGI("body_trace", "tool=%s result=%s", name, result.c_str());
  ESP_LOGI("body_trace", "tool_result_delivered=%d", int(delivered));
}

pikoo::PluginRuntime plugin_runtime{
    backend,
    {[](std::string_view id) -> const pikoo::Plugin * {
       for (const auto &plugin : extensions)
         if (id == plugin.id)
           return &plugin;
       return nullptr;
     },
     now, device_status, execute_body, [](int v) { idle_percent = v; },
     [] {
#if PIKOO_HAS_CAMERA
       return module_seen && camera_worker && !strcmp(pikoo::camera::error(), "not_probed");
#else
       return false;
#endif
     },
     [] {
#if PIKOO_HAS_CAMERA
       return module_seen && camera_worker && !muted && voice_connected;
#else
       return false;
#endif
     },
     [](pikoo::ToolTask task, const std::string &cap, const std::string &action) {
       pending_action = {std::move(task), cap, action};
     },
     bool(PIKOO_VIEW_EYES),
     [](const std::string &result, bool delivered) {
       trace_body_result("body_set_audio", result, delivered);
     },
     trace_body_result}};
