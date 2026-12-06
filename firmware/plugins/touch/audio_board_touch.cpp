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
  constexpr uint8_t touch_points = 0x01;
  uint8_t data[14];
  // The AXS5106L example selects the register with a STOP before reading.
  if (!touch ||
      i2c_master_transmit(touch, &touch_points, 1, 15) != ESP_OK ||
      i2c_master_receive(touch, data, sizeof(data), 15) != ESP_OK ||
      !(data[1] & 0x0f))
    return false;
  x = (uint16_t(data[2] & 0x0f) << 8) | data[3];
  y = (uint16_t(data[4] & 0x0f) << 8) | data[5];
  return true;
}
} // namespace board
