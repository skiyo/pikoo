// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "profiles.hpp"
#include "pikoo_agent.hpp"
#include <optional>

namespace pikoo::wifi {
struct Command {
  enum Kind { ScanAgain, Join, Forget, Exit } kind;
  WifiProfile profile;
};
// One bounded, newline-delimited POST. No recursive JSON on the HTTP stack.
// The form sends UTF-8 bytes directly, preserving spaces, +, %, & and quotes.
inline bool printable(const std::string &s) {
  for (size_t i = 0; i < s.size();) {
    auto c = uint8_t(s[i++]);
    if (c < 32 || c == 127)
      return false;
    if (c < 128)
      continue;
    if (c < 0xc2 || c > 0xf4)
      return false;
    int n = c < 0xe0 ? 1 : (c < 0xf0 ? 2 : 3);
    if (i + n > s.size())
      return false;
    auto next = uint8_t(s[i]);
    if ((c == 0xe0 && next < 0xa0) || (c == 0xed && next >= 0xa0) ||
        (c == 0xf0 && next < 0x90) || (c == 0xf4 && next >= 0x90))
      return false;
    while (n--)
      if ((s[i++] & 0xc0) != 0x80)
        return false;
  }
  return true;
}
inline std::optional<Command> parse_command(const std::string &body) {
  if (body == "scan")
    return Command{Command::ScanAgain, {}};
  if (body == "exit")
    return Command{Command::Exit, {}};
  if (body.size() > 112)
    return {};
  if (body.compare(0, 7, "forget\n") == 0) {
    WifiProfile p{body.substr(7), {}};
    if (p.valid() && printable(p.ssid))
      return Command{Command::Forget, std::move(p)};
  } else if (body.compare(0, 5, "join\n") == 0) {
    auto sep = body.find('\n', 5);
    if (sep == std::string::npos)
      return {};
    WifiProfile p{body.substr(5, sep - 5), body.substr(sep + 1)};
    if (p.valid() && printable(p.ssid) && printable(p.password))
      return Command{Command::Join, std::move(p)};
  }
  return {};
}
// Serialize only the allow-listed public fields. No generic config endpoint.
inline std::string public_state(const Profiles &book, const Scan &nearby,
                                const std::string &token, const char *status) {
  auto o = object();
  if (!o || !cJSON_AddStringToObject(o.get(), "token", token.c_str()) ||
      !cJSON_AddStringToObject(o.get(), "status", status))
    return {};
  auto saved = cJSON_AddArrayToObject(o.get(), "saved");
  auto seen = cJSON_AddArrayToObject(o.get(), "nearby");
  if (!saved || !seen)
    return {};
  for (auto &p : book.saved)
    if (printable(p.ssid))
      cJSON_AddItemToArray(saved, cJSON_CreateString(p.ssid.c_str()));
  for (auto &ap : nearby) {
    auto item = object();
    if (!item || !printable(ap.name))
      continue;
    cJSON_AddStringToObject(item.get(), "ssid", ap.name.c_str());
    cJSON_AddBoolToObject(item.get(), "secured", ap.secured);
    cJSON_AddNumberToObject(item.get(), "rssi", ap.strength);
    cJSON_AddItemToArray(seen, item.release());
  }
  return json(o.get());
}
} // namespace pikoo::wifi
