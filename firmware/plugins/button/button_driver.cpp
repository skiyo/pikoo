// SPDX-License-Identifier: Apache-2.0
#include "button_driver.hpp"
#include "hardware_io.hpp"
#include "hardware_profile.hpp"

#if PIKOO_DRIVER_TCA9555
#include "tca9555.hpp"
#endif
namespace board {
esp_err_t user_buttons_read(bool &voice, bool &camera, bool &shutter) {
  using namespace pikoo::hardware;
#if PIKOO_DRIVER_TCA9555
  if (ConversationPin.line >= 0 && ButtonPin.line >= 0 && ShutterPin.line >= 0 &&
      ConversationPin.line / 8 == ButtonPin.line / 8 &&
      ShutterPin.line / 8 == ButtonPin.line / 8) {
    uint8_t bits = 0;
    const auto result = tca9555::read_port(ButtonPin.line / 8, bits);
    if (result != ESP_OK) return result;
    auto down = [bits](Wire w) { return bool(bits & (1u << (w.line % 8))) != w.active_low; };
    voice = down(ConversationPin);
    camera = down(ButtonPin);
    shutter = down(ShutterPin);
    return ESP_OK;
  }
#endif
  auto sample = [](Wire pin, bool &down) {
    down = false;
    return (pin.line < 0 && pin.gpio < 0) || read(pin, down) == ESP_OK;
  };
  return sample(ConversationPin, voice) && sample(ButtonPin, camera) &&
         sample(ShutterPin, shutter) ? ESP_OK : ESP_FAIL;
}
static pikoo::hardware::Wire binding(Key key) {
  using namespace pikoo::hardware;
  return key == Key::Conversation ? ConversationPin : key == Key::Shutter ? ShutterPin : ButtonPin;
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
