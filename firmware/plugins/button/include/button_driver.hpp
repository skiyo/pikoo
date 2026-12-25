// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "esp_err.h"

namespace board {
enum class Key { Primary, Library, Call };
esp_err_t user_buttons_read(bool &k1, bool &camera, bool &k3);
esp_err_t user_button_init(Key key = Key::Primary);
esp_err_t user_button_read(bool &down, Key key = Key::Primary);
}
