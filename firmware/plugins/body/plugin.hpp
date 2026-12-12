// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_body.hpp"
#include "pikoo_runtime.hpp"

namespace pikoo::plugins {
inline bool install_body(PluginRuntime &r, const PluginManifest &m) {
  auto state = [&r] { return r.ready("audio") || r.ready("display"); };
  auto perform = [&r] {
    return r.ready("audio") || (r.hooks.eyes && r.ready("display"));
  };
  return r.add(m, [state] { return state() ? "ready" : "unavailable"; }) &&
         r.body_tool(Body::state_definition(), state) &&
         r.body_tool(Body::perform_definition(), perform, [&r](cJSON *schema) {
           auto action = cJSON_GetObjectItemCaseSensitive(
               field(field(schema, "parameters"), "properties"), "action");
           if (!action)
             return;
           const bool eyes = r.hooks.eyes && r.ready("display");
           if (!eyes) {
             auto choices = parse(R"(["stop_speaking","sleep","mute_microphone"])");
             cJSON_ReplaceItemInObjectCaseSensitive(action, "enum", choices.release());
             cJSON_ReplaceItemInObjectCaseSensitive(
                 schema, "description", cJSON_CreateString(
                     "Stop speaking, end chat or mute the microphone on explicit request."));
           } else if (!r.ready("audio")) {
             auto choices = cJSON_GetObjectItemCaseSensitive(action, "enum");
             if (!choices)
               return;
             for (auto a = choices->child; a;) {
               auto next = a->next;
               std::string_view name(a->valuestring);
               if (name == "sleep" || name == "mute_microphone" || name == "stop_speaking")
                 cJSON_Delete(cJSON_DetachItemViaPointer(choices, a));
               a = next;
             }
           }
         });
}
} // namespace pikoo::plugins
