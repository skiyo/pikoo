// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_runtime.hpp"

namespace pikoo::plugins {
inline bool install_search(PluginRuntime &r, const PluginManifest &manifest) {
  auto m = manifest;
  if (!r.extract)
    m.actions = R"(["web_search","weather_forecast"])";
  auto ready = [&r] { return r.search && r.ready("wifi"); };
  return r.backend.register_search_tools(ready) &&
         r.add(m, [&r, ready] {
           if (!r.search)
             return "needs_config";
           return ready() ? "ready" : "unavailable";
         });
}
} // namespace pikoo::plugins
