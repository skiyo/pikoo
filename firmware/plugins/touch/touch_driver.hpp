// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstdint>
#include "esp_err.h"

namespace board {
esp_err_t touch_init();
bool touch_read(uint16_t &x, uint16_t &y);
}
