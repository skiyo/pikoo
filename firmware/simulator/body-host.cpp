// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#include "pikoo_body.hpp"
#include <iostream>
using namespace pikoo;
int main(int argc, char **argv) {
  if (argc == 2 && std::string(argv[1]) == "--schemas") {
    auto o = Json(cJSON_CreateArray(), cJSON_Delete);
    for (auto &d : Body::definitions())
      cJSON_AddItemToArray(o.get(), parse(d).release());
    std::cout << json(o.get());
    return 0;
  }
  Body body(
      [](int v) { return Body::Applied{true, true, v}; },
      [](int v) { return Body::Applied{true, true, v}; },
      [](const std::string &) { return true; });
  std::string line;
  while (std::getline(std::cin, line)) {
    auto r = parse(line);
    if (!r)
      return 2;
    auto ms = field(r.get(), "at_ms");
    uint64_t at = ms ? uint64_t(ms->valuedouble) : 0;
    if (auto tool = text(r.get(), "tool"); !tool.empty()) {
      auto args = field(r.get(), "arguments");
      std::cout << body.call(text(r.get(), "id"), tool, json(args), at)
                << std::endl;
    }
  }
}
