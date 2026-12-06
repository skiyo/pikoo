// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#include "board.hpp"
#include "board_i2c.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace board {
namespace {
i2c_master_dev_handle_t touch;
}
esp_err_t touch_init() {
  auto status = expander_output(1, false);
  if (status != ESP_OK)
    return status;
  vTaskDelay(pdMS_TO_TICKS(20));
  status = expander_output(1, true);
  if (status != ESP_OK)
    return status;
  vTaskDelay(pdMS_TO_TICKS(100));
  i2c_master_bus_handle_t bus;
  status = i2c_master_get_bus_handle(I2C_NUM_0, &bus);
  return status == ESP_OK ? i2c::connect(bus, 0x63, touch) : status;
}
bool touch_read(uint16_t &x, uint16_t &y) {
  uint8_t data[14];
  if (!touch || i2c::read_register(touch, 0, data, sizeof(data)) != ESP_OK ||
      !(data[1] & 0x0f))
    return false;
  x = (uint16_t(data[2] & 0x0f) << 8) | data[3];
  y = (uint16_t(data[4] & 0x0f) << 8) | data[5];
  return true;
}
} // namespace board
