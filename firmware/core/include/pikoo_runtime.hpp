// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_backend.hpp"
#include "pikoo_plugin.hpp"
#include <initializer_list>

namespace pikoo {
// Hardware callbacks run on the session task. The simulator supplies the same
// contract with in-memory peripherals. Only the board may confirm a photo.
struct PluginHooks {
  std::function<const Plugin *(std::string_view)> find;
  uint64_t (*now)();
  std::function<std::string()> status;
  std::function<std::string(const std::string &, const std::string &,
                            const std::string &, uint64_t)> body;
  std::function<void(int)> set_idle;
  std::function<bool()> camera_pending, camera_connected;
  std::function<void(ToolTask, const std::string &, const std::string &)> start;
  bool eyes;
  void (*volume_result)(const std::string &, bool) = nullptr;
  void (*body_result)(const char *, const std::string &, bool) = nullptr;
};

class PluginRuntime {
public:
  BackendAgent &backend;
  PluginHooks hooks;
  CapabilityRegistry capabilities;
  bool storage = false, search = false, extract = false;

  PluginRuntime(BackendAgent &agent, PluginHooks hooks)
      : backend(agent), hooks(std::move(hooks)) {}
  PluginRuntime(const PluginRuntime &) = delete;
  PluginRuntime &operator=(const PluginRuntime &) = delete;

  bool configure(const AgentConfig &config, bool storage_ready,
                 bool (*install)(PluginRuntime &), LiveAgent *live = nullptr) {
    backend.configure(config);
    capabilities = {};
    storage = storage_ready;
    search = config.search_enabled;
    extract = search && !config.extract_url.empty();
    if (!install(*this)) {
      capabilities = {};
      backend.tools() = {};
      backend.protect(false);
      if (live)
        live->capabilities_ = {};
      return false;
    }
    if (live)
      live->capabilities_ = [this] {
        return " At connection, available or on-demand: " +
               capabilities.snapshot(true) +
               ". For changes ask device_status or device_capabilities. ";
      };
    backend.protect(storage && backend.tools().contains("memory_search"), [this] {
      return capabilities.snapshot(true) + "\n" + capabilities.skills();
    });
    return true;
  }

  bool ready(std::string_view name) const {
    auto p = hooks.find(name);
    return p && p->state() == PluginState::Ready;
  }

  // A manifest without a custom probe is tied to its physical extension.
  bool add(const PluginManifest &m, std::function<std::string()> state = {}) {
    auto p = hooks.find(m.id);
    if (!state) {
      if (!p)
        return false;
      state = [p] { return plugin_state_name(p->state()); };
    }
    return capabilities.register_capability(
        {m.id, m.description, m.actions, m.dependencies, std::move(state),
         m.skill, p, m.version, m.permission});
  }

  // Check each installer's own registrations before filtering a turn's tools.
  using Installer = bool (*)(PluginRuntime &, const PluginManifest &);
  bool install(const PluginManifest &m, std::initializer_list<const char *> tools,
               Installer bind = nullptr) {
    const auto &registry = backend.tools();
    const auto before = registry.size();
    if (!(bind ? bind(*this, m) : add(m)))
      return false;
    const auto *p = hooks.find(m.id);
    if (p && !p->compiled)
      return registry.size() == before;
    if (registry.size() != before + tools.size())
      return false;
    for (const auto name : tools)
      if (!registry.contains(name, before))
        return false;
    return true;
  }

  bool body_tool(const std::string &definition, ToolRegistry::Available available,
                 ToolRegistry::Describe describe = {}) {
    auto schema = parse(definition);
    const auto name = text(schema.get(), "name");
    return backend.tools().add(
        definition,
        [this, name](const std::string &id, const std::string &args, uint64_t at) {
          const auto token = backend.token();
          auto result = hooks.body(id, name, args, at);
          const bool delivered = backend.complete_tool(token, id, result, hooks.now());
          if (hooks.body_result)
            hooks.body_result(name.c_str(), result, delivered);
        },
        std::move(available), std::move(describe));
  }

  bool action(const std::string &cap, const std::string &tool,
              const std::string &actions, std::function<bool()> available) {
    auto schema =
        R"({"type":"function","name":")" + tool +
        R"(","description":"User requested local )" + cap +
        R"( control","parameters":{"type":"object","properties":{"action":{"type":"string","enum":)" +
        actions + R"(}},"required":["action"],"additionalProperties":false}})";
    return register_async_tool(
        backend, schema, std::move(available), 6500,
        [this, cap](ToolTask task, const PluginCall &call) {
          auto args = parse(call.arguments);
          if (!cJSON_IsObject(args.get()) || cJSON_GetArraySize(args.get()) != 1 ||
              !cJSON_IsString(field(args.get(), "action"))) {
            complete_tool(backend, task, R"({"error":"invalid_arguments"})", call.now);
            return;
          }
          hooks.start(std::move(task), cap, text(args.get(), "action"));
        });
  }
};
} // namespace pikoo
