// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "hardware_types.hpp"
#include "pikoo_plugin.hpp"

namespace pikoo::hardware {
class CameraPlugin {
public:
  explicit constexpr CameraPlugin(const Driver *instance) : instance_(instance) {}

  void initialize(bool (*probe)(const Driver &)) {
    ready_ = instance_ && probe && probe(*instance_);
  }

  PluginState state(bool enabled = true) const {
    if (!instance_)
      return PluginState::Absent;
    if (!enabled)
      return PluginState::Disabled;
    return ready_ ? PluginState::Ready : PluginState::Unavailable;
  }

private:
  const Driver *instance_;
  bool ready_ = false;
};
} // namespace pikoo::hardware
