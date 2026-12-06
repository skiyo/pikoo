#pragma once

#include "esp_err.h"
#include <cstdint>

namespace board {
esp_err_t sd_mount(uint64_t &capacity_bytes);
esp_err_t sd_unmount();
} // namespace board
