// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
bool BackendAgent::register_search_tools(ToolRegistry::Available ready) {
  auto add = [this](const char *name, const char *desc, const char *props,
                    const char *required, ToolRegistry::Available available) {
    return tools_.add(
        tool_definition(name, desc, props, required),
        [this, name](const std::string &, const std::string &args, uint64_t now) {
          search(name, args, now);
        },
        std::move(available));
  };
  if (!add("web_search", "Search current public information and return source links",
           R"({"query":{"type":"string"}})", R"(["query"])", ready) ||
      !add("read_webpage", "Extract public HTTPS webpage content through the configured search provider",
           R"({"url":{"type":"string"}})", R"(["url"])",
           [this, ready] { return !config_.extract_url.empty() && ready(); }))
    return false;
  return tools_.add(
      tool_definition(
          "weather_forecast",
          "Use the requested city, then the latest relevant city named by the user. "
          "Otherwise pass an empty city string to use the device default. "
          "days from today (0 today, 1 tomorrow). Require matching "
          "place, date and sources.",
          R"({"city":{"type":"string"},"days":{"type":"integer","minimum":0,"maximum":14}})",
          R"(["city","days"])"),
      [this](const std::string &, const std::string &args, uint64_t now) {
        auto a = parse(args);
        auto days = field(a.get(), "days");
        if (!cJSON_IsNumber(days) || days->valuedouble != days->valueint ||
            days->valueint < 0 || days->valueint > 14)
          return result(tool_error("invalid_date"), now);
        if (!cJSON_IsString(field(a.get(), "city")))
          return result(tool_error("city_required"), now);
        auto city = text(a.get(), "city");
        const bool fallback = city.empty();
        if (fallback) city = default_city_;
        if (city.empty() || city.size() > 96 ||
            city.find_first_of("\r\n") != city.npos)
          return result(tool_error("city_required"), now);
        if (TurnPolicy(city_context_).user.find(TurnPolicy(city).user) ==
                std::string::npos &&
            city != default_city_)
          return result(tool_error("city_required"), now);
        auto stamp = clock_local(config_.timezone, std::time(nullptr),
                                 days->valueint);
        if (stamp.empty())
          return result(tool_error("clock_unsynced"), now);
        weather_city_ = city;
        if (fallback && !config_.country.empty() && city == config_.city)
          weather_city_ += ", " + config_.country;
        weather_date_ = stamp.substr(0, 10);
        auto q = object();
        put(q.get(), "query",
            "Weather forecast, temperature and rain for " + weather_city_ + " on " +
                weather_date_ +
                ". Cite reliable current meteorological sources.");
        return search("web_search", json(q.get()), now);
      },
      std::move(ready));
}
