// SPDX-License-Identifier: Apache-2.0
#include "power_manager.hpp"
#if PIKOO_CAMERA_COMPANION && CONFIG_PM_LIGHT_SLEEP_CALLBACKS
esp_err_t IRAM_ATTR PowerManager::after_sleep(int64_t us, void *arg) {
    auto &p = *static_cast<PowerManager *>(arg);
    if (us > 0) {
      const auto elapsed = uint32_t(us) + p.remainder_;
      p.remainder_ = elapsed % 1000u;
      p.sleep_ms_.fetch_add(elapsed / 1000u, std::memory_order_relaxed);
      p.sleeps_.fetch_add(1, std::memory_order_relaxed);
    }
    return ESP_OK;
  }
#endif
