// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#include "touch_driver.hpp"
#include "hardware_i2c.hpp"
#include "runtime_metrics.hpp"
#include "hardware_io.hpp"
#include "hardware_profile.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace board {
using namespace pikoo::hardware;
namespace {
i2c_master_dev_handle_t touch;
}
esp_err_t touch_init() {
  auto status = write(TouchReset, true);
  if (status != ESP_OK)
    return status;
  vTaskDelay(pdMS_TO_TICKS(20));
  status = write(TouchReset, false);
  if (status != ESP_OK)
    return status;
  vTaskDelay(pdMS_TO_TICKS(100));
  i2c_master_bus_handle_t bus;
  status = i2c_bus(TouchBus, bus);
  return status == ESP_OK ? i2c::connect(bus, TouchAddress, touch) : status;
}
bool module_ack() {
  i2c_master_bus_handle_t bus;
  return touch && i2c_bus(TouchBus, bus) == ESP_OK &&
         i2c_master_probe(bus, TouchAddress, 15) == ESP_OK;
}
TouchSample touch_read(uint16_t &x, uint16_t &y) {
  constexpr uint8_t touch_points = 0x01;
  uint8_t data[14];
  // The AXS5106L example selects the register with a STOP before reading.
  if (!touch) return TouchSample::Error;
  bool reading = false;
  esp_err_t status = ESP_OK;
#if PIKOO_HAS_CAMERA && PIKOO_DRIVER_TCA9555
  if (!i2c::try_read_stopped(touch, touch_points, data, sizeof(data), 15, status, reading))
    return TouchSample::Deferred;
#else
  status = i2c_master_transmit(touch, &touch_points, 1, 15);
  if (status == ESP_OK) {
    reading = true;
    status = i2c_master_receive(touch, data, sizeof(data), 15);
  }
#endif
  if (status != ESP_OK) {
    pikoo::runtime::touch_last_code = uint32_t(status);
    pikoo::runtime::touch_last_phase = reading ? 2 : 1;
    return TouchSample::Error;
  }
  if ((data[1] & 0x0f) > 1)
    return TouchSample::Multiple;
  if (!(data[1] & 0x0f)) return TouchSample::Released;
  x = (uint16_t(data[2] & 0x0f) << 8) | data[3];
  y = (uint16_t(data[4] & 0x0f) << 8) | data[5];
  return TouchSample::Down;
}
} // namespace board
