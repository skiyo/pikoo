// SPDX-License-Identifier: Apache-2.0
#include "tca9555.hpp"
#include "hardware_i2c.hpp"
#include "hardware_io.hpp"
#include "hardware_profile.hpp"
#include <mutex>

namespace pikoo::hardware::tca9555 {
namespace {
i2c_master_dev_handle_t device;
std::mutex bus_lock;

esp_err_t connect() {
  if (device)
    return ESP_OK;
  i2c_master_bus_handle_t bus;
  const auto status = i2c_bus(ExpanderBus, bus);
  return status == ESP_OK ? i2c::connect(bus, ExpanderAddress, device) : status;
}

esp_err_t update(int reg, int line, bool high) {
  uint8_t value = 0;
  auto status = i2c::read_register(device, reg, &value, 1);
  if (status != ESP_OK)
    return status;
  uint8_t mask = 1u << (line % 8);
  uint8_t next = high ? value | mask : value & ~mask;
  if (next == value)
    return ESP_OK;
  uint8_t command[]{static_cast<uint8_t>(reg), next};
  return i2c_master_transmit(device, command, sizeof(command), 15);
}
} // namespace

esp_err_t configure_input(int line) {
  std::lock_guard<std::mutex> lock(bus_lock);
  const auto status = connect();
  return status == ESP_OK ? update(6 + line / 8, line, true) : status;
}

esp_err_t read_port(int port, uint8_t &value) {
  if (port < 0 || port > 1) return ESP_ERR_INVALID_ARG;
  std::lock_guard<std::mutex> lock(bus_lock);
  const auto status = connect();
  // Sensor startup uses the same bus. Allow one debounce interval for this
  // single read. An actual error still disarms all buttons until release.
  const auto reg = static_cast<uint8_t>(port);
  return status == ESP_OK ? i2c_master_transmit_receive(device, &reg, 1, &value, 1, 25)
                          : status;
}

esp_err_t read(int line, bool &high) {
  std::lock_guard<std::mutex> lock(bus_lock);
  const auto status = connect();
  if (status != ESP_OK)
    return status;
  uint8_t value = 0;
  const auto result = i2c::read_register(device, line / 8, &value, 1);
  if (result == ESP_OK)
    high = value & (1u << (line % 8));
  return result;
}

esp_err_t write(int line, bool high) {
  std::lock_guard<std::mutex> lock(bus_lock);
  auto status = connect();
  if (status == ESP_OK)
    status = update(2 + line / 8, line, high);
  return status == ESP_OK ? update(6 + line / 8, line, false) : status;
}
} // namespace pikoo::hardware::tca9555
