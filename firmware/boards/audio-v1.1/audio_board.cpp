// Waveshare ESP32-S3-AUDIO-Board v1.1. The TCA9555 also controls the
// USB/camera mux. Preserve all bits unrelated to the requested output.
#include "board.hpp"
#include "board_i2c.hpp"
#include <mutex>

namespace board {
namespace {
i2c_master_dev_handle_t expander;
std::mutex io_mutex;
constexpr uint8_t UserKeyMask = 1 << 2; // TCA9555 P12, active low.

esp_err_t update_bit(uint8_t reg, uint8_t mask, bool high) {
  uint8_t value = 0;
  auto status = i2c::read_register(expander, reg, &value, 1);
  if (status != ESP_OK)
    return status;
  uint8_t next = high ? value | mask : value & ~mask;
  if (next == value)
    return ESP_OK;
  uint8_t command[] = {reg, next};
  return i2c_master_transmit(expander, command, sizeof(command), 15);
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
  return i2c::connect(bus, 0x20, expander);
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
esp_err_t user_button_init() {
  if (!expander)
    return ESP_ERR_INVALID_STATE;
  std::lock_guard<std::mutex> lock(io_mutex);
  const auto status = update_bit(7, UserKeyMask, true);
  bool pressed;
  return status == ESP_OK ? user_button_read(pressed) : status;
}
esp_err_t user_button_read(bool &down) {
  if (!expander)
    return ESP_ERR_INVALID_STATE;
  uint8_t value = 0;
  const auto status = i2c::read_register(expander, 1, &value, 1);
  if (status == ESP_OK)
    down = !(value & UserKeyMask);
  return status;
}
} // namespace board
