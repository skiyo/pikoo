// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_backend.hpp"
#include <atomic>
#include <string_view>

namespace pikoo {
inline constexpr unsigned PluginSdkVersion = 1;

enum class PluginState {
  Absent,
  Disabled,
  NeedsConfig,
  Connecting,
  Unavailable,
  Ready
};

inline const char *plugin_state_name(PluginState state) {
  switch (state) {
  case PluginState::Absent:
    return "absent";
  case PluginState::Disabled:
    return "disabled";
  case PluginState::NeedsConfig:
    return "needs_config";
  case PluginState::Connecting:
    return "connecting";
  case PluginState::Ready:
    return "ready";
  case PluginState::Unavailable:
    return "unavailable";
  }
  return "unavailable";
}

// The device owns the descriptor and its state for the lifetime of the Agent.
struct Plugin {
  const char *id;
  bool compiled;
  std::atomic<bool> &enabled;
  PluginState (*probe)();
  bool (*dependencies_enabled)() = nullptr;
  void (*on_change)(bool) = nullptr;
  bool default_enabled = true;

  PluginState state() const {
    if (!compiled)
      return PluginState::Absent;
    if (!enabled || (dependencies_enabled && !dependencies_enabled()))
      return PluginState::Disabled;
    return probe ? probe() : PluginState::Unavailable;
  }
};

struct PluginCall {
  const std::string &id;
  const std::string &arguments;
  uint64_t now;
};
using PluginExecutor = std::function<std::string(const PluginCall &)>;

struct PluginTool {
  std::string definition;
  PluginExecutor execute;
  uint64_t (*clock)();
  std::string_view skill{};
  void (*observe)(const std::string &result, bool delivered) = nullptr;
};

inline bool register_plugin_tool(BackendAgent &agent, const Plugin &plugin,
                                 PluginTool tool) {
  if (!plugin.compiled || !tool.execute || !tool.clock ||
      tool.skill.size() > 1024 ||
      tool.skill.find('\0') != std::string_view::npos)
    return false;
  auto schema = parse(tool.definition);
  if (!cJSON_IsString(field(schema.get(), "description")))
    return false;
  if (!tool.skill.empty()) {
    auto description = text(schema.get(), "description") + "\n\n";
    description.append(tool.skill);
    auto replacement =
        Json(cJSON_CreateString(description.c_str()), cJSON_Delete);
    if (!replacement || !cJSON_ReplaceItemInObjectCaseSensitive(
                            schema.get(), "description", replacement.get()))
      return false;
    replacement.release();
  }
  return agent.tools().add(
      json(schema.get()),
      [&agent, execute = std::move(tool.execute), clock = tool.clock,
       observe = tool.observe](const std::string &id,
                               const std::string &arguments, uint64_t now) {
        const auto token = agent.token();
        auto args = parse(arguments);
        std::string result = R"({"error":"invalid_arguments"})";
        if (cJSON_IsObject(args.get())) {
          result = execute({id, arguments, now});
          if (result.size() > 16 * 1024 || !cJSON_IsObject(parse(result).get()))
            result = R"({"error":"invalid_plugin_result"})";
        }
        const bool delivered = agent.complete_tool(token, id, result, clock());
        if (observe)
          observe(result, delivered);
      },
      [&plugin] { return plugin.state() == PluginState::Ready; });
}
} // namespace pikoo
