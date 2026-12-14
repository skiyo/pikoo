// SPDX-License-Identifier: Apache-2.0
#include "button_driver.hpp"
#include "hardware_io.hpp"
#include "hardware_profile.hpp"

#if PIKOO_DRIVER_TCA9555
#include "tca9555.hpp"
#endif
namespace board {
esp_err_t user_buttons_read(bool camera, bool voice, bool &camera_down, bool &voice_down) {
#if PIKOO_DRIVER_TCA9555
  using namespace pikoo::hardware;
  const auto a = ButtonPin, b = ConversationPin;
  if (camera && voice && a.line >= 0 && b.line >= 0 && a.line / 8 == b.line / 8) {
    uint8_t bits = 0;
    const auto result = tca9555::read_port(a.line / 8, bits);
    if (result == ESP_OK) {
      camera_down = bool(bits & (1u << (a.line % 8))) != a.active_low;
      voice_down = bool(bits & (1u << (b.line % 8))) != b.active_low;
    }
    return result;
  }
#endif
  if (camera && user_button_read(camera_down) != ESP_OK) return ESP_FAIL;
  return voice ? user_button_read(voice_down, Key::Conversation) : ESP_OK;
}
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
