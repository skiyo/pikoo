// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "driver/i2c_master.h"

namespace pikoo::hardware::i2c {
#if PIKOO_HAS_CAMERA && PIKOO_DRIVER_TCA9555
// False means another client already owns or is waiting for the shared
// bus. Do not synthesize a sample, including a finger release.
bool try_read_stopped(i2c_master_dev_handle_t device, uint8_t reg, uint8_t *data,
                      size_t count, int timeout_ms, esp_err_t &status, bool &reading);
#endif
inline esp_err_t read_register(i2c_master_dev_handle_t device, uint8_t reg,
                               uint8_t *data, size_t count) {
  return i2c_master_transmit_receive(device, &reg, 1, data, count, 15);
}
inline esp_err_t connect(i2c_master_bus_handle_t bus, uint8_t addr,
                         i2c_master_dev_handle_t &device) {
  auto status = i2c_master_probe(bus, addr, 15);
  if (status != ESP_OK)
    return status;
  i2c_device_config_t cfg{};
  cfg.device_address = addr;
  cfg.scl_speed_hz = 100000;
  return i2c_master_bus_add_device(bus, &cfg, &device);
}
} // namespace pikoo::hardware::i2c
