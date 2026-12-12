// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_runtime.hpp"

namespace pikoo::plugins {
inline bool install_memory(PluginRuntime &r, const PluginManifest &m) {
  return r.backend.register_memory_tools() &&
         r.add(m, [&r] { return r.storage ? "ready" : "unavailable"; });
}
} // namespace pikoo::plugins
