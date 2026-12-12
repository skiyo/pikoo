// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
// Session task only. Neither the LLM nor USB can post physical photo events.
pikoo::CapabilityRegistry capabilities;
bool screen_lit() {
#if PIKOO_DRIVER_JD9853
  return display_enabled && display_ready && board::lcd147::screen_visible();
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
#if PIKOO_HAS_CAMERA
    if (op.capability == "camera" && op.started &&
        photo_flow.stage() == PhotoStage::Preview)
      reset_photo();
#endif
    return done(at >= op.ticket.deadline ? "timeout" : "cancelled");
  }
  if (op.capability == "display") {
    if (op.action != "on" && op.action != "off")
      return done("invalid_arguments");
    const bool on = op.action == "on";
    if (!op.started) {
#if PIKOO_HAS_CAMERA
      if (photo_flow.stage() != PhotoStage::Idle &&
          photo_flow.stage() != PhotoStage::Preview)
        return done("busy");
      if (!on && photo_flow.stage() == PhotoStage::Preview)
        reset_photo();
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
  if (at - op.stable < 250 || voice_exit || voice_click)
    return;
  // The shutter terminates Live and invalidates the originating backend scope.
  // The JPEG receipt is the real review transition, never a speculative reply.
  op = {};
  take_photo(at);
#else
  done("unavailable");
#endif
}

void register_agent_tools() {
  using namespace pikoo;
  for (const auto &plugin : extensions) {
    std::string id = plugin.id;
    std::string_view skill;
    std::string actions = R"(["status"])", deps = "[]", permission = "read",
                desc = id;
    if (id == "camera") {
      actions = R"(["open","capture","close","status"])";
      deps = R"(["display"])";
      skill = skills::camera;
      desc = "Local viewfinder and camera, physical confirmation for vision";
      permission = "explicit_local_only";
    } else if (id == "display") {
      actions = R"(["on","off","brightness"])";
      skill = skills::display;
      permission = "explicit";
    } else if (id == "rgb") {
      actions = R"(["idle_percent"])";
      skill = skills::rgb;
      permission = "decorative_only";
    } else if (id == "volume") {
      actions = R"(["gain_db","delta_db","percent"])";
      deps = R"(["audio"])";
      permission = "explicit";
    } else if (id == "wake")
      deps = R"(["audio"])";
    else if (id == "touch")
      deps = R"(["display"])";
    capabilities.register_capability(
        {id, desc, actions, deps,
         [&plugin, id]() -> std::string {
#if PIKOO_HAS_CAMERA
           if (id == "camera" && camera_enabled && camera_worker) {
             if (!display_ready || !display_enabled)
               return "unavailable";
             if (!strcmp(camera::error(), "not_probed"))
               return "not_probed";
           }
#endif
           return plugin_state_name(plugin.state());
         },
         skill, &plugin, 1, permission});
  }
  capabilities.register_capability(
      {"memory", "Persistent explicit household records",
       R"(["search","list","save","update","forget","clear"])", "[]",
       [] { return family_ready ? "ready" : "unavailable"; }, skills::memory,
       nullptr, 2, "explicit_write_confirm_clear"});
  capabilities.register_capability(
      {"search", "Sourced web and weather lookup",
       R"(["web_search","weather_forecast"])", R"(["wifi"])",
       [] {
         return !agent_config.search_enabled ? "needs_config"
                : network_ready()            ? "ready"
                                             : "unavailable";
       },
       skills::search});
  capabilities.register_capability(
      {"clock", "Local synchronized clock", R"(["now"])", "[]",
       [] { return time(nullptr) >= 1700000000 ? "ready" : "unavailable"; }});
  capabilities.register_capability(
      {"session", "Voice conversation",
       R"(["stop_speaking","sleep","mute_microphone"])", R"(["audio"])",
       [] { return audio_ready && audio_enabled ? "ready" : "unavailable"; },
       skills::interaction, nullptr, 1, "explicit"});
#if PIKOO_VIEW_EYES
  capabilities.register_capability(
      {"eyes", "Rendered eyes", R"(["blink","gaze","expression"])",
       R"(["display"])",
       [] {
         return display_ready && display_enabled ? "ready" : "unavailable";
       },
       skills::eyes, nullptr, 1, "explicit"});
#endif
  agent.capabilities_ = [] {
    return " At connection, available or on-demand: " +
           capabilities.snapshot(true) +
           ". For changes ask device_status or device_capabilities. ";
  };
  backend.protect(family_ready, [] {
    return capabilities.snapshot(true) + "\n" + capabilities.skills();
  });
  for (std::string name : {"device_status", "device_capabilities"}) {
    std::string schema =
        R"({"type":"function","name":")" + name +
        R"(","description":"Read current device )" +
        (name == "device_status" ? "state and measurements"
                                 : "capabilities and permissions") +
        R"(","parameters":{"type":"object","properties":{},"additionalProperties":false}})";
    backend.tools().add(schema, [name](const std::string &id,
                                       const std::string &, uint64_t at) {
      backend.complete_tool(backend.token(), id,
                            name == "device_status" ? device_status()
                                                    : capabilities.snapshot(),
                            at);
    });
  }
#if PIKOO_HAS_RGB
  backend.tools().add(
      R"({"type":"function","name":"rgb_control","description":"Set idle decoration only, 0 disables idle light.","parameters":{"type":"object","properties":{"idle_percent":{"type":"integer","minimum":0,"maximum":100}},"required":["idle_percent"],"additionalProperties":false}})",
      [](const std::string &id, const std::string &args, uint64_t at) {
        auto obj = parse(args);
        auto v = pikoo::field(obj.get(), "idle_percent");
        std::string result = R"({"error":"invalid_setting"})";
        if (cJSON_IsNumber(v) && v->valueint == v->valuedouble &&
            v->valueint >= 0 && v->valueint <= 100) {
          idle_percent = v->valueint;
          result = R"({"applied":true,"idle_percent":)" +
                   std::to_string(v->valueint) + "}";
        }
        backend.complete_tool(backend.token(), id, result, at);
      },
      [] { return rgb_ready && rgb_enabled; });
#endif
  auto add = [](std::string cap, std::string name, std::string actions) {
    auto schema =
        R"({"type":"function","name":")" + name +
        R"(","description":"User requested local )" + cap +
        R"( control","parameters":{"type":"object","properties":{"action":{"type":"string","enum":)" +
        actions + R"(}},"required":["action"],"additionalProperties":false}})";
    register_async_tool(
        backend, schema,
        [cap] {
          if (!display_ready || !display_enabled)
            return false;
#if PIKOO_HAS_CAMERA
          if (cap == "camera")
            return camera_enabled && camera_worker && !muted &&
                   voice_connected &&
                   (camera::detected() ||
                    !strcmp(camera::error(), "not_probed"));
#endif
          return cap == "display";
        },
        6500,
        [cap](ToolTask task, const PluginCall &call) {
          auto args = parse(call.arguments);
          pending_action = {task, cap, text(args.get(), "action")};
        });
  };
  add("display", "display_power", R"(["on","off"])");
#if PIKOO_HAS_CAMERA
  add("camera", "camera_control", R"(["open","close","capture","status"])");
#endif
}
