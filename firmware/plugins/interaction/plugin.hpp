// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_runtime.hpp"

namespace pikoo::plugins {
inline bool install_session(PluginRuntime &r, const PluginManifest &m) {
  return r.add(m, [&r] { return r.ready("audio") ? "ready" : "unavailable"; });
}
} // namespace pikoo::plugins
