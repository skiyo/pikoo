// Waveshare ESP32-S3-AUDIO-Board v1.1. The TCA9555 also controls the
// USB/camera mux. Preserve all bits unrelated to the requested output.
#include "board.hpp"
#include "driver/i2c_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <mutex>

namespace board {
namespace {
i2c_master_dev_handle_t expander, touch;
std::mutex io_mutex;

esp_err_t read_register(i2c_master_dev_handle_t device, uint8_t reg,
                        uint8_t *data, size_t count) {
  return i2c_master_transmit_receive(device, &reg, 1, data, count, 15);
}
esp_err_t update_bit(uint8_t reg, uint8_t mask, bool high) {
  uint8_t value = 0;
  auto status = read_register(expander, reg, &value, 1);
  if (status != ESP_OK)
    return status;
  uint8_t next = high ? value | mask : value & ~mask;
  if (next == value)
    return ESP_OK;
  uint8_t command[] = {reg, next};
  return i2c_master_transmit(expander, command, sizeof(command), 15);
}
esp_err_t connect(i2c_master_bus_handle_t bus, uint8_t addr,
                  i2c_master_dev_handle_t &device) {
  auto status = i2c_master_probe(bus, addr, 15);
  if (status != ESP_OK)
    return status;
  i2c_device_config_t cfg{};
  cfg.device_address = addr;
  cfg.scl_speed_hz = 100000;
  return i2c_master_bus_add_device(bus, &cfg, &device);
}
} // namespace
esp_err_t expander_init() {
  i2c_master_bus_config_t cfg{};
  cfg.i2c_port = I2C_NUM_0;
  cfg.sda_io_num = Sda;
  cfg.scl_io_num = Scl;
  cfg.clk_source = I2C_CLK_SRC_DEFAULT;
  cfg.glitch_ignore_cnt = 7;
  cfg.flags.enable_internal_pullup = true;
  i2c_master_bus_handle_t bus;
  auto status = i2c_new_master_bus(&cfg, &bus);
  if (status != ESP_OK)
    return status;
  return connect(bus, 0x20, expander);
}
esp_err_t expander_output(uint8_t bit, bool level) {
  if (!expander)
    return ESP_ERR_INVALID_STATE;
  std::lock_guard<std::mutex> lock(io_mutex);
  uint8_t bank = bit / 8;
  uint8_t mask = 1 << (bit % 8);
  auto status = update_bit(2 + bank, mask, level);
  return status == ESP_OK ? update_bit(6 + bank, mask, false) : status;
}
bool user_button_down() {
  uint8_t value;
  return expander && read_register(expander, 1, &value, 1) == ESP_OK &&
         !(value & (1 << 2)); // K2 is P12, active low.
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
  return status == ESP_OK ? connect(bus, 0x63, touch) : status;
}
bool touch_read(uint16_t &x, uint16_t &y) {
  uint8_t data[14];
  if (!touch || read_register(touch, 0, data, sizeof(data)) != ESP_OK ||
      !(data[1] & 0x0f))
    return false;
  x = (uint16_t(data[2] & 0x0f) << 8) | data[3];
  y = (uint16_t(data[4] & 0x0f) << 8) | data[5];
  return true;
}
} // namespace board
