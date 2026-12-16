// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_config.hpp"
#include <algorithm>
#include <cstdint>
#include <utility>

namespace pikoo::wifi {
struct AccessPoint {
  std::string name;
  bool secured;
  int strength;
};
using Scan = std::vector<AccessPoint>;

// A single bounded attempt per observed network. Never pass an unknown SSID
// to the driver or use a protected profile on an open namesake.
inline WifiProfiles alternatives(const WifiProfiles &saved, Scan seen) {
  std::sort(seen.begin(), seen.end(),
            [](auto &a, auto &b) { return a.strength > b.strength; });
  WifiProfiles result;
  for (auto &ap : seen) {
    for (size_t i = 1; i < saved.size(); ++i) {
      const auto &p = saved[i];
      if (p.ssid == ap.name && !p.password.empty() == ap.secured &&
          std::none_of(result.begin(), result.end(),
                       [&](auto &entry) { return entry.ssid == ap.name; }))
        result.push_back(p);
    }
  }
  return result;
}

using Save = bool (*)(const WifiProfiles &);
struct Profiles {
  WifiProfiles saved;
  Save store = nullptr;
  bool commit(WifiProfiles next) {
    if (!store || !store(next))
      return false;
    saved.swap(next);
    return true;
  }
  bool remove(const std::string &name) {
    auto next = saved;
    for (auto it = next.begin(); it != next.end(); ++it)
      if (it->ssid == name) {
        next.erase(it);
        return commit(std::move(next));
      }
    return false;
  }
  // Both callers have verified the SSID and IP lease. The persisted order
  // records recency across boots without relying on time sync or timestamps.
  bool remember(const WifiProfile &p) {
    if (!saved.empty() && saved.front().ssid == p.ssid &&
        saved.front().password == p.password)
      return true;
    auto next = saved;
    // Evict only in the staged copy. A password change must not evict a peer.
    if (next.size() == MaxNetworks &&
        std::none_of(next.begin(), next.end(),
                     [&](const auto &known) { return known.ssid == p.ssid; }))
      next.pop_back();
    return prefer_network(next, p) && commit(std::move(next));
  }
};

// The session task owns this state. Polling /state never extends a session.
struct Setup {
  static constexpr uint64_t IdleMs = 180000, TestMs = 12000;
  uint64_t until = 0, testing_until = 0;
  WifiProfile pending;
  const char *status = "idle";
  bool complete = false;
  void start(uint64_t now) {
    *this = Setup{};
    until = now + IdleMs;
  }
  bool expired(uint64_t now) const { return now >= until; }
  bool begin(WifiProfile candidate, uint64_t now) {
    if (testing_until || complete || expired(now))
      return false;
    until = now + IdleMs;
    if (!candidate.valid()) {
      status = "invalid";
      return false;
    }
    testing_until = now + TestMs;
    pending = std::move(candidate);
    status = "testing";
    return true;
  }
  void finish(Profiles &book, const std::string &connected, uint64_t now) {
    if (!testing_until)
      return;
    const bool joined =
        !expired(now) && now < testing_until && pending.ssid == connected;
    complete = joined && book.remember(pending);
    status = complete ? "saved" : (joined ? "storage" : "failed");
    pending = {};
    testing_until = 0;
    if (complete)
      until = now + 2800;
  }
};
} // namespace pikoo::wifi
