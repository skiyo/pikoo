// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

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
// Additive API. All probes and completions run on the device session task.
// Generated from plugin.json and SKILL.md. All strings have static storage.
struct PluginManifest {
  const char *id, *description, *actions, *dependencies, *permission, *skill;
  unsigned version;
};
struct Capability {
  std::string id, description, actions, dependencies;
  std::function<std::string()> state;
  std::string_view skill{};
  const Plugin *plugin = nullptr;
  unsigned version = 1;
  std::string permission = "read";
};
class CapabilityRegistry {
public:
  bool register_capability(Capability item);
  std::string snapshot(bool compact = false) const;
  std::string skills() const;

private:
  std::vector<Capability> items_;
};
struct ToolTask {
  uint64_t session = 0, token = 0, task = 0, deadline = 0;
  std::string call;
  bool cancelled = false;
  bool active(const BackendAgent &agent) const;
};
using StartTool = std::function<void(ToolTask, const PluginCall &)>;
bool register_async_tool(BackendAgent &, const std::string &definition,
                         std::function<bool()> available, uint32_t timeout_ms,
                         StartTool start);
bool complete_tool(BackendAgent &, ToolTask &, const std::string &result,
                   uint64_t now);
bool cancel_tool(BackendAgent &, ToolTask &, uint64_t now);
} // namespace pikoo
