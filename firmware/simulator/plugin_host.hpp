// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_body.hpp"
#include "pikoo_catalog.hpp"
#include "pikoo_sim_board.hpp"
#include <array>
#include <iterator>

namespace pikoo::sim {
// Host peripherals are deterministic. No microphone, files, images or sockets.
class PluginHost {
  std::array<std::atomic<bool>, std::size(Board)> flags{};
  std::vector<Plugin> extensions;
  int idle = 100;
  bool screen = true, preview = false, muted = false, connected = false;
  ToolTask pending;
  std::string capability, action;
  Body make_body() {
    return Body{[](int value) { return Body::Applied{true, true, value}; },
                [](int value) { return Body::Applied{true, true, value}; },
                [this](const std::string &name) {
                  if (name == "mute_microphone")
                    muted = true;
                  return true;
                }};
  }
  Body body = make_body();

  const Plugin *find(std::string_view id) const {
    for (const auto &p : extensions)
      if (id == p.id)
        return &p;
    return nullptr;
  }

  std::string execute(const std::string &id, const std::string &tool,
                      const std::string &args, uint64_t at) {
    auto op = parse(args);
    const auto key = text(op.get(), "action");
    const bool session = key == "sleep" || key == "stop_speaking" ||
                         key == "mute_microphone";
    if (tool == "body_perform" &&
        (session ? !runtime.ready("audio") : !Eyes || !runtime.ready("display")))
      return R"({"error":"capability_unavailable"})";
    body.context(muted, muted ? "muted" : "listening");
    auto result = parse(body.call(id, tool, args, at));
    if (!runtime.ready("volume")) {
      cJSON_DeleteItemFromObject(result.get(), "gain_db");
      cJSON_DeleteItemFromObject(result.get(), "volume_percent");
    }
    if (!runtime.ready("display"))
      cJSON_DeleteItemFromObject(result.get(), "brightness_percent");
    if (!Eyes || !runtime.ready("display")) {
      cJSON_DeleteItemFromObject(result.get(), "expression");
      cJSON_DeleteItemFromObject(result.get(), "gaze");
    }
    return json(result.get());
  }

  std::string status() {
    auto state = parse(execute("", "body_get_state", "{}", now));
    cJSON_AddBoolToObject(state.get(), "simulated", true);
    cJSON_AddBoolToObject(state.get(), "screen_visible", screen && runtime.ready("display"));
    cJSON_AddBoolToObject(state.get(), "network", runtime.ready("wifi"));
    if (runtime.ready("rgb"))
      cJSON_AddNumberToObject(state.get(), "idle_percent", idle);
    if (runtime.ready("camera"))
      cJSON_AddStringToObject(state.get(), "camera", preview ? "preview" : "idle");
    return json(state.get());
  }

public:
  inline static thread_local uint64_t now = 0;
  PluginRuntime runtime;
  explicit PluginHost(BackendAgent &agent)
      : runtime(agent, {
            [this](std::string_view id) { return find(id); }, [] { return now; },
            [this] { return status(); },
            [this](const auto &id, const auto &tool, const auto &args, uint64_t at) {
              return execute(id, tool, args, at);
            },
            [this](int value) { idle = value; },
            [] { return false; },
            [this] { return connected && !muted && runtime.ready("audio"); },
            [this](ToolTask task, const std::string &cap, const std::string &op) {
              pending = std::move(task);
              capability = cap;
              action = op;
            },
            Eyes}) {
    for (size_t i = 0; i < std::size(Board); ++i)
      extensions.push_back({Board[i].id, Board[i].compiled, flags[i],
                            [] { return PluginState::Ready; }});
  }

  bool configure(const AgentConfig &config, LiveAgent *live = nullptr) {
    pending = {};
    screen = true;
    muted = preview = false;
    idle = 100;
    connected = !config.live.url.empty();
    for (size_t i = 0; i < std::size(Board); ++i) {
      const auto &item = Board[i];
      bool enabled = item.enabled;
      for (const auto &setting : config.plugins)
        if (setting.id == item.id)
          enabled = setting.enabled;
      flags[i] = item.compiled && enabled;
    }
    for (auto id : {"volume", "wake"})
      if (!runtime.ready("audio"))
        find(id)->enabled = false;
    if (!runtime.ready("display"))
      find("touch")->enabled = false;
    body = make_body();
    body.gain_ceiling = config.max_volume_db;
    body.brightness_floor = 5;
    body.initialize(std::min(Gain, config.max_volume_db), 60);
    return runtime.configure(config, true, plugins::install_catalog, live);
  }

  // Simulate a frame or a panel acknowledgement on the next session tick.
  void tick(uint64_t at) {
    if (!pending.session)
      return;
    auto ticket = std::move(pending);
    pending = {};
    if (!ticket.active(runtime.backend))
      return;
    if (at >= ticket.deadline || !runtime.ready("display") ||
        (capability == "camera" && (!runtime.ready("camera") || muted || !connected))) {
      cancel_tool(runtime.backend, ticket, at);
      return;
    }
    if (capability == "display") {
      screen = action == "on";
      if (!screen)
        preview = false;
    } else if (action == "status") {
      complete_tool(runtime.backend, ticket, status(), at);
      return;
    } else if (action == "capture") {
      // No local JPEG or physical confirmation in the simulator.
      complete_tool(runtime.backend, ticket, R"({"error":"no_simulated_frame"})", at);
      return;
    } else {
      preview = action == "open";
      if (preview)
        screen = true;
    }
    auto result = object();
    cJSON_AddBoolToObject(result.get(), "simulated", true);
    cJSON_AddBoolToObject(result.get(), "applied", true);
    cJSON_AddStringToObject(result.get(), "action", action.c_str());
    cJSON_AddStringToObject(result.get(), "state",
        capability == "display" ? (screen ? "on" : "off") : (preview ? "preview" : "closed"));
    complete_tool(runtime.backend, ticket, json(result.get()), at);
  }
};
} // namespace pikoo::sim
