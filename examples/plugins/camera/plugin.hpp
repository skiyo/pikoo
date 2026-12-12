// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_runtime.hpp"

namespace pikoo::plugins {
inline bool install_camera(PluginRuntime &r, const PluginManifest &manifest) {
  if (!r.add(manifest))
    return false;
  auto available = [&r] {
    return r.ready("camera") && r.ready("display") && r.hooks.camera_connected();
  };
  auto start = [&r](ToolTask ticket, const PluginCall &call) {
    auto input = parse(call.arguments);
    auto op = text(input.get(), "action");
    if (!cJSON_IsObject(input.get()) || cJSON_GetArraySize(input.get()) != 1 ||
        (op != "open" && op != "close")) {
      complete_tool(r.backend, ticket, R"({"error":"invalid_arguments"})", call.now);
      return;
    }
    // Copy the action. Only the host's next tick may return a preview receipt.
    r.hooks.start(std::move(ticket), "camera", op);
  };
  return register_async_tool(
      r.backend,
      R"({"type":"function","name":"camera_control","description":"Open or close the example viewfinder.","parameters":{"type":"object","properties":{"action":{"type":"string","enum":["open","close"]}},"required":["action"],"additionalProperties":false}})",
      available, 6500, start);
}
} // namespace pikoo::plugins
