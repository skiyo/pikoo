// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#include "volume_plugin.hpp"
#include "esp_log.h"
#include "pikoo_body.hpp"

extern "C" const char volume_skill[] asm("_binary_volume_skill_md_start");

namespace board {
bool register_volume_tool(pikoo::BackendAgent &agent,
                          const pikoo::Plugin &plugin,
                          pikoo::PluginExecutor execute, uint64_t (*clock)()) {
  return pikoo::register_plugin_tool(
      agent, plugin,
      {pikoo::Body::volume_definition(), std::move(execute), clock,
       volume_skill, [](const std::string &result, bool delivered) {
         ESP_LOGI("body_trace", "tool=body_set_audio result=%s",
                  result.c_str());
         ESP_LOGI("body_trace", "tool_result_delivered=%d", int(delivered));
       }});
}
} // namespace board
