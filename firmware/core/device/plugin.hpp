// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_runtime.hpp"

namespace pikoo::plugins {
inline bool install_device(PluginRuntime &r, const PluginManifest &m) {
  if (!r.add(m, [] { return "ready"; }))
    return false;
  for (std::string name : {"device_status", "device_capabilities"}) {
    auto schema =
        R"({"type":"function","name":")" + name +
        R"(","description":"Read current device )" +
        (name == "device_status" ? "state and measurements"
                                 : "capabilities and permissions") +
        R"(","parameters":{"type":"object","properties":{},"additionalProperties":false}})";
    if (!r.backend.tools().add(schema, [&r, name](const std::string &id,
                                                const std::string &, uint64_t at) {
          auto result = name == "device_status" ? r.hooks.status()
                                                 : r.capabilities.snapshot();
          r.backend.complete_tool(r.backend.token(), id, result, at);
        }))
      return false;
  }
  return true;
}
} // namespace pikoo::plugins
