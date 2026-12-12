// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_body.hpp"
#include "pikoo_runtime.hpp"

namespace pikoo::plugins {
inline bool install_volume(PluginRuntime &r, const PluginManifest &manifest) {
  // add() publishes the generated Skill only while this speaker is ready.
  if (!r.add(manifest))
    return false;
  const auto &speaker = *r.hooks.find(manifest.id);
  auto execute = [&r](const PluginCall &call) {
    // The stock body executor validates mode/value, clamps and deduplicates.
    return r.hooks.body(call.id, "body_set_audio", call.arguments, call.now);
  };
  return register_plugin_tool(r.backend, speaker,
                              {Body::volume_definition(), execute, r.hooks.now});
}
} // namespace pikoo::plugins
