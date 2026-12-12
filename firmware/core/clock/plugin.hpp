// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_runtime.hpp"
#include <ctime>

namespace pikoo::plugins {
inline bool install_clock(PluginRuntime &r, const PluginManifest &m) {
  auto ready = [] { return std::time(nullptr) >= 1700000000; };
  return r.backend.register_clock_tool(ready) &&
         r.add(m, [ready] { return ready() ? "ready" : "unavailable"; });
}
} // namespace pikoo::plugins
