// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "esp_err.h"
#include <string>

namespace pikoo::wifi {
using Disconnected = void (*)();

esp_err_t configure(const std::string &ssid, const std::string &password,
                    Disconnected on_disconnect);
esp_err_t set_enabled(bool enabled);
bool radio_running();
bool connected();
int rssi();
} // namespace pikoo::wifi
