// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_body.hpp"
#include "pikoo_runtime.hpp"

namespace pikoo::plugins {
inline bool install_display(PluginRuntime &r, const PluginManifest &m) {
  if (!r.add(m))
    return false;
  if (!r.hooks.find(m.id)->compiled)
    return true;
  auto usable = [&r] { return r.ready("display"); };
  return r.body_tool(Body::display_definition(), usable) &&
         r.action(m.id, "display_power", R"(["on","off"])", usable);
}
} // namespace pikoo::plugins
