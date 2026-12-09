// SPDX-License-Identifier: Apache-2.0
#include "button_driver.hpp"
#include "hardware_io.hpp"
#include "hardware_profile.hpp"

namespace board {
esp_err_t user_button_init() {
  const auto status = pikoo::hardware::configure_input(pikoo::hardware::ButtonPin);
  bool down = false;
  return status == ESP_OK ? user_button_read(down) : status;
}

esp_err_t user_button_read(bool &down) {
  return pikoo::hardware::read(pikoo::hardware::ButtonPin, down);
}
}
