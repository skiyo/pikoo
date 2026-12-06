// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_plugin.hpp"

namespace board {
bool register_volume_tool(pikoo::BackendAgent &agent,
                          const pikoo::Plugin &plugin,
                          pikoo::PluginExecutor execute, uint64_t (*clock)());
}
