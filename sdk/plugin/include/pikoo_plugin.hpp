// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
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

class BackendAgent;
bool register_plugin_tool(BackendAgent &agent, const Plugin &plugin,
                          PluginTool tool);
} // namespace pikoo
