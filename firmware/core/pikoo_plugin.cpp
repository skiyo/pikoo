// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#include "pikoo_plugin.hpp"
#include "pikoo_backend.hpp"

namespace pikoo {
bool register_plugin_tool(BackendAgent &agent, const Plugin &plugin,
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
bool CapabilityRegistry::register_capability(Capability item) {
  if (item.id.empty() || !item.state || items_.size() >= 32 ||
      item.skill.size() > 1024 || item.skill.find('\0') != std::string_view::npos ||
      !cJSON_IsArray(parse(item.actions).get()) ||
      !cJSON_IsArray(parse(item.dependencies).get()))
    return false;
  for (const auto &it : items_)
    if (it.id == item.id)
      return false;
  items_.push_back(std::move(item));
  return true;
}
std::string CapabilityRegistry::snapshot(bool compact) const {
  auto root = object();
  cJSON_AddStringToObject(root.get(), "device", "Pikoo");
  auto caps = cJSON_AddObjectToObject(root.get(), "capabilities");
  for (const auto &it : items_) {
    const auto state = it.state();
    bool ready = state == "ready", probe = state == "not_probed";
    if (compact && !ready && !probe)
      continue;
    auto r = cJSON_AddObjectToObject(caps, it.id.c_str());
    cJSON_AddStringToObject(r, "state", state.c_str());
    cJSON_AddItemToObject(r, "actions",
                          parse(ready || probe ? it.actions : "[]").release());
    if (it.id == "camera")
      cJSON_AddBoolToObject(r, "upload_requires_confirmation", true);
    if (it.id == "memory")
      cJSON_AddBoolToObject(r, "persistent", true);
    if (compact)
      continue;
    cJSON_AddNumberToObject(r, "version", it.version);
    cJSON_AddStringToObject(r, "description", it.description.c_str());
    cJSON_AddStringToObject(r, "permission", it.permission.c_str());
    cJSON_AddBoolToObject(r, "compiled", !it.plugin || it.plugin->compiled);
    cJSON_AddBoolToObject(r, "enabled",
                          !it.plugin || it.plugin->enabled.load());
    cJSON_AddBoolToObject(r, "configured",
                          state != "needs_config" && state != "absent" &&
                              state != "disabled");
    cJSON_AddBoolToObject(r, "ready", ready);
    cJSON_AddItemToObject(r, "dependencies", parse(it.dependencies).release());
  }
  return json(root.get());
}
std::string CapabilityRegistry::skills() const {
  std::string out;
  for (const auto &it : items_) {
    auto state = it.state();
    if (!it.skill.empty() && (state == "ready" || state == "not_probed")) {
      out += "\n";
      out.append(it.skill);
    }
  }
  return out;
}
bool ToolTask::active(const BackendAgent &a) const {
  return !cancelled && session && a.scope() == session && token == a.token() &&
         task == a.task();
}
bool register_async_tool(BackendAgent &a, const std::string &definition,
                         std::function<bool()> available, uint32_t timeout,
                         StartTool start) {
  if (!timeout || !start || !available)
    return false;
  return a.tools().add(
      definition,
      [&a, timeout, start = std::move(start)](
          const std::string &id, const std::string &args, uint64_t now) {
        ToolTask t{a.scope(), a.token(), a.begin_task(),
                   std::min(a.deadline(), now + timeout), id};
        start(t, {id, args, now});
      },
      std::move(available));
}
bool complete_tool(BackendAgent &a, ToolTask &t, const std::string &result,
                   uint64_t now) {
  if (!t.active(a))
    return false;
  t.cancelled = true;
  auto value = now >= t.deadline ? R"({"ok":false,"error":"timeout"})" : result;
  if (value.size() > 16384 || !cJSON_IsObject(parse(value).get()))
    value = R"({"ok":false,"error":"invalid_plugin_result"})";
  return a.complete_tool(t.token, t.call, value, now);
}
bool cancel_tool(BackendAgent &a, ToolTask &t, uint64_t now) {
  return complete_tool(a, t, R"({"ok":false,"error":"cancelled"})", now);
}
} // namespace pikoo
