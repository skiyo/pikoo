// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_runtime.hpp"

namespace pikoo::plugins {
inline bool install_rgb(PluginRuntime &r, const PluginManifest &m) {
  if (!r.add(m))
    return false;
  if (!r.hooks.find(m.id)->compiled)
    return true;
  return r.backend.tools().add(
      R"({"type":"function","name":"rgb_control","description":"Set idle decoration only, 0 disables it.","parameters":{"type":"object","properties":{"idle_percent":{"type":"integer","minimum":0,"maximum":100}},"required":["idle_percent"],"additionalProperties":false}})",
      [&r](const std::string &id, const std::string &args, uint64_t at) {
        auto obj = parse(args);
        auto v = field(obj.get(), "idle_percent");
        std::string result = R"({"error":"invalid_setting"})";
        if (cJSON_IsNumber(v) && v->valueint == v->valuedouble &&
            v->valueint >= 0 && v->valueint <= 100 &&
            cJSON_GetArraySize(obj.get()) == 1) {
          r.hooks.set_idle(v->valueint);
          result = R"({"applied":true,"idle_percent":)" +
                   std::to_string(v->valueint) + "}";
        }
        r.backend.complete_tool(r.backend.token(), id, result, at);
      },
      [&r] { return r.ready("rgb"); });
}
} // namespace pikoo::plugins
