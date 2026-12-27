// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <utility>
namespace pikoo {
struct Endpoint {
  std::string host, path;
  uint16_t port = 443;
  bool valid = false;
};
Endpoint endpoint(const std::string &url, const char *scheme);
inline constexpr char DeepSeekSearchUrl[] =
    "https://api.deepseek.com/v1/tools/search";
struct ServiceConfig {
  std::string protocol, url, api_key, model;
  std::string authorization() const {
    return api_key.empty() ? "" : "Bearer " + api_key;
  }
};
struct NetworkConfig {
  std::string proxy_url, proxy_basic;
};
struct PluginSetting {
  std::string id;
  bool enabled;
};
struct WifiProfile {
  std::string ssid, password;
  bool valid() const {
    return !ssid.empty() && ssid.size() <= 32 && password.size() <= 63 &&
           (password.empty() || password.size() >= 8) &&
           ssid.find('\0') == std::string::npos &&
           password.find('\0') == std::string::npos;
  }
};
using WifiProfiles = std::vector<WifiProfile>;
constexpr size_t MaxNetworks = 10;
// Index zero is the preferred network. Do not evict another saved network.
inline bool prefer_network(WifiProfiles &book, WifiProfile profile) {
  if (!profile.valid()) return false;
  for (auto i=book.begin(); i!=book.end(); ++i) {
    if (i->ssid == profile.ssid) {
      book.erase(i);
      break;
    }
  }
  if (book.size() >= MaxNetworks) return false;
  book.insert(book.begin(), std::move(profile));
  return true;
}
struct AgentConfig {
  static constexpr size_t Limit = 16384;
  WifiProfiles networks;
  std::string name = "Pikoo", language = "en", instructions;
  std::string pronunciation, pronunciation_en;
  std::string country, city; // Read-only defaults, never part of the persona.
  std::string pronunciation_guide() const;
  std::string profile; // Private, read-only household data, never a system instruction.
  ServiceConfig live, llm, search;
  std::string voice = "marin", extract_url;
  int max_volume_db = 0;
  std::string timezone = "Asia/Shanghai";
  unsigned audio_rate = 16000;
  bool search_enabled = false, search_direct = false;
  NetworkConfig network;
  std::vector<PluginSetting> plugins;
};
bool decode_config(const std::string &payload, AgentConfig &out,
                   std::string &error);
std::string connect_request(const std::string &host, uint16_t port,
                            const std::string &proxy_basic);
} // namespace pikoo
