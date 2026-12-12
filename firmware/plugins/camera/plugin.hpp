// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_runtime.hpp"
#include "camera_plugin.hpp"

namespace pikoo::plugins {
inline std::string camera_state(const PluginRuntime &r) {
  return camera_state(*r.hooks.find("camera"), r.ready("display"),
                      r.hooks.camera_pending());
}

inline bool install_camera(PluginRuntime &r, const PluginManifest &m) {
  auto p = r.hooks.find(m.id);
  if (!p || !r.add(m, [&r] { return camera_state(r); }))
    return false;
  return !p->compiled || r.action(m.id, "camera_control", m.actions, [&r] {
    const auto state = camera_state(r);
    return (state == "ready" || state == "not_probed") &&
           r.hooks.camera_connected();
  });
}
} // namespace pikoo::plugins
