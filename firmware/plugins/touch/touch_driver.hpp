// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstdint>
#include "esp_err.h"

namespace board {
esp_err_t touch_init();
enum class TouchSample { Error, Deferred, Released, Down, Multiple };
bool module_ack();
TouchSample touch_read(uint16_t &x, uint16_t &y);
}
