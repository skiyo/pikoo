// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_body.hpp"
#include "pikoo_runtime.hpp"

namespace pikoo::plugins {
inline bool install_volume(PluginRuntime &r, const PluginManifest &m) {
  if (!r.add(m))
    return false;
  const auto &plugin = *r.hooks.find(m.id);
  // The capability already carries the board-specific Skill.
  return !plugin.compiled || register_plugin_tool(
      r.backend, plugin,
      {Body::volume_definition(),
       [&r](const PluginCall &call) {
         return r.hooks.body(call.id, "body_set_audio", call.arguments, call.now);
       },
       r.hooks.now, {}, r.hooks.volume_result});
}
} // namespace pikoo::plugins
