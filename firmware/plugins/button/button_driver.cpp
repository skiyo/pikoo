// SPDX-License-Identifier: Apache-2.0
#include "button_driver.hpp"
#include "hardware_io.hpp"
#include "hardware_profile.hpp"

namespace board {
static pikoo::hardware::Wire binding(Key key) {
  using namespace pikoo::hardware;
  return key == Key::Conversation ? ConversationPin : ButtonPin;
}
esp_err_t user_button_init(Key key) {
  auto pin = binding(key);
  if (pin.gpio < 0 && pin.line < 0)
    return ESP_ERR_NOT_SUPPORTED;
  const auto status = pikoo::hardware::configure_input(pin);
  bool down = false;
  return status == ESP_OK ? user_button_read(down, key) : status;
}
esp_err_t user_button_read(bool &down, Key key) {
  return pikoo::hardware::read(binding(key), down);
}
}
