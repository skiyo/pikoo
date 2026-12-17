// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "esp_err.h"
#include "profiles.hpp"

#define PIKOO_WIFI_SETUP                                                       \
  (PIKOO_CAMERA_COMPANION && PIKOO_DRIVER_JD9853 && PIKOO_HAS_BUTTON &&        \
   PIKOO_HAS_WIFI)
namespace pikoo::wifi {
using Disconnected = void (*)();
void initialize(WifiProfiles profiles, Save store);
size_t count();
esp_err_t configure(Disconnected on_disconnect);
esp_err_t set_enabled(bool enabled);
uint32_t promotion_errors();
bool promotion_pending();
uint64_t promotion_deadline();
void poll(uint64_t now);
bool radio_running();
bool connected();
int rssi();
#if PIKOO_WIFI_SETUP
struct SetupScreen {
  std::string name, password;
  unsigned step = 0;
};
bool start_setup(uint64_t now);
void end_setup();
bool setting_up();
SetupScreen setup_screen();
#endif
} // namespace pikoo::wifi
