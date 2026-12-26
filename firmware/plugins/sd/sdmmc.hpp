#pragma once

#include "esp_err.h"
#include <cstdint>

namespace board {
esp_err_t sd_mount(uint64_t &capacity_bytes);
esp_err_t sd_unmount();
bool sd_present();
// SD worker only. Ephemeral mount hint, never logged or used as a signature.
uint64_t sd_card_hint();
uint64_t sd_free_bytes();
} // namespace board
