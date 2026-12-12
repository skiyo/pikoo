// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_plugin.hpp"

namespace pikoo::plugins {
// The sensor can be opened on demand, but only with a working viewfinder.
inline const char *camera_state(const Plugin &camera, bool display, bool pending) {
  if (!camera.compiled)
    return "absent";
  if (!camera.enabled)
    return "disabled";
  if (!display)
    return "unavailable";
  return pending ? "not_probed" : plugin_state_name(camera.state());
}
} // namespace pikoo::plugins
