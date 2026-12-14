// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "nvs.h"
#include "session_trace.hpp"
#include <cstdio>

// Only the session task marks stability and records one fault per boot.
// Never erase a damaged namespace to recover a counter.
class BootJournal {
  bool stable_ = false, recorded_ = false;
  uint8_t strikes_ = 0;
  bool save(uint8_t value) {
    nvs_handle_t h;
    if (nvs_open("pikoo_boot", NVS_READWRITE, &h) != ESP_OK) return false;
    const bool ok = nvs_set_u8(h, "unstable", value) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    return ok;
  }
public:
  char previous[80]{};
  bool automatic = false;
  void start(bool power) {
    nvs_handle_t h;
    if (nvs_open("pikoo_boot", NVS_READWRITE, &h) != ESP_OK) return;
    const auto r = nvs_get_u8(h, "unstable", &strikes_);
    size_t length = sizeof(previous);
    if (nvs_get_str(h, "fault", previous, &length) != ESP_OK) previous[0] = 0;
    nvs_close(h);
    if (r != ESP_OK && r != ESP_ERR_NVS_NOT_FOUND) return;
    automatic = save(strikes_ < 3 ? strikes_ + 1 : 3) &&
                pikoo::diagnostic::auto_dial(power, strikes_);
  }
  void tick(uint64_t at) {
    if (!stable_ && at >= 30000) {
      stable_ = true;
      save(0);
    }
  }
  void fault(uint32_t boot, int reset, const pikoo::diagnostic::Summary &last) {
    if (recorded_ || !last.finished || !last.session) return;
    recorded_ = true;
    nvs_handle_t h;
    if (nvs_open("pikoo_boot", NVS_READWRITE, &h) != ESP_OK) return;
    char summary[80];
    snprintf(summary, sizeof summary, "%08x/%d/%s/%s/%s", unsigned(boot), reset,
             name(last.wake.source), last.phase, last.reason);
    if (nvs_set_str(h, "fault", summary) == ESP_OK) nvs_commit(h);
    nvs_close(h);
  }
};
