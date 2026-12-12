// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
bool BackendAgent::register_clock_tool(ToolRegistry::Available ready) {
  return tools_.add(
      tool_definition("clock_now", "Read synchronized local date, weekday and time.",
                      "{}", "[]"),
      [this](const std::string &, const std::string &, uint64_t now) {
        auto stamp = clock_local(config_.timezone, std::time(nullptr));
        if (stamp.empty())
          return result(tool_error("clock_unsynced"), now);
        auto r = object();
        put(r.get(), "local_time", stamp);
        put(r.get(), "timezone", config_.timezone);
        result(json(r.get()), now);
      },
      std::move(ready));
}
