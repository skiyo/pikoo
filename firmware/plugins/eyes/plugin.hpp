// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_runtime.hpp"

namespace pikoo::plugins {
inline bool install_eyes(PluginRuntime &r, const PluginManifest &m) {
  return !r.hooks.eyes ||
         r.add(m, [&r] { return r.ready("display") ? "ready" : "unavailable"; });
}
} // namespace pikoo::plugins
