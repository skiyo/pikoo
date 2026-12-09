// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "driver/i2c_master.h"
#include "hardware_types.hpp"

namespace pikoo::hardware {
esp_err_t i2c_bus(I2c config, i2c_master_bus_handle_t &bus);
esp_err_t configure_input(Wire wire);
esp_err_t read(Wire wire, bool &active);
esp_err_t write(Wire wire, bool active);
}
