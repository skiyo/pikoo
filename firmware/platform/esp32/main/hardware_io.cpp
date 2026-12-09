// SPDX-License-Identifier: Apache-2.0
#include "hardware_io.hpp"
#include "driver/gpio.h"
#if PIKOO_DRIVER_TCA9555
#include "tca9555.hpp"
#endif
#include <mutex>

namespace pikoo::hardware {
esp_err_t i2c_bus(I2c pin, i2c_master_bus_handle_t &bus) {
  static std::mutex lock_bus;
  std::lock_guard<std::mutex> lock(lock_bus);
  const auto port = static_cast<i2c_port_num_t>(pin.port);
  if (i2c_master_get_bus_handle(port, &bus) == ESP_OK)
    return ESP_OK;
  i2c_master_bus_config_t config{};
  config.i2c_port = port;
  config.sda_io_num = static_cast<gpio_num_t>(pin.sda);
  config.scl_io_num = static_cast<gpio_num_t>(pin.scl);
  config.clk_source = I2C_CLK_SRC_DEFAULT;
  config.glitch_ignore_cnt = 7;
  config.flags.enable_internal_pullup = true;
  return i2c_new_master_bus(&config, &bus);
}

esp_err_t configure_input(Wire wire) {
#if PIKOO_DRIVER_TCA9555
  if (wire.line >= 0)
    return tca9555::configure_input(wire.line);
#endif
  if (wire.gpio < 0)
    return ESP_ERR_INVALID_ARG;
  gpio_config_t config{};
  config.pin_bit_mask = 1ULL << wire.gpio;
  config.mode = GPIO_MODE_INPUT;
  config.pull_up_en = wire.active_low ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE;
  config.pull_down_en = wire.active_low ? GPIO_PULLDOWN_DISABLE : GPIO_PULLDOWN_ENABLE;
  return gpio_config(&config);
}

esp_err_t read(Wire wire, bool &active) {
  bool high;
#if PIKOO_DRIVER_TCA9555
  if (wire.line >= 0) {
    const auto status = tca9555::read(wire.line, high);
    if (status != ESP_OK)
      return status;
  } else
#endif
  {
    if (wire.gpio < 0)
      return ESP_ERR_INVALID_ARG;
    high = gpio_get_level(static_cast<gpio_num_t>(wire.gpio));
  }
  active = high != wire.active_low;
  return ESP_OK;
}

esp_err_t write(Wire wire, bool active) {
  const bool high = active != wire.active_low;
#if PIKOO_DRIVER_TCA9555
  if (wire.line >= 0)
    return tca9555::write(wire.line, high);
#endif
  if (wire.gpio < 0)
    return ESP_ERR_INVALID_ARG;
  const auto pin = static_cast<gpio_num_t>(wire.gpio);
  const auto status = gpio_set_level(pin, high);
  return status == ESP_OK ? gpio_set_direction(pin, GPIO_MODE_OUTPUT) : status;
}
} // namespace pikoo::hardware
