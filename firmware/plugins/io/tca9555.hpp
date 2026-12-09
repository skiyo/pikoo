// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "esp_err.h"

namespace pikoo::hardware::tca9555 {
esp_err_t configure_input(int line);
esp_err_t read(int line, bool &high);
esp_err_t write(int line, bool high);
}
