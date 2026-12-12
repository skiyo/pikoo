// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#include "volume_extension.hpp"
#include "board_audio.hpp"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include <algorithm>
#include <atomic>
#include <mutex>

namespace board {
namespace {
std::mutex volume_mutex;
std::atomic<bool> saved_volume{false};
} // namespace

int stored_speaker_gain() {
  int gain = PIKOO_CAMERA_COMPANION ? -6 : DefaultSpeakerGain;
  nvs_handle_t saved;
  if (nvs_open("pikoo", NVS_READWRITE, &saved) == ESP_OK) {
    int32_t level = -24;
    if (nvs_get_i32(saved, "volume_db", &level) == ESP_OK && level >= -50 &&
        level <= 0)
      gain = level;
#ifdef PIKOO_VOLUME_BOOT_UPGRADE
    // One-time, explicitly requested installed-device volume upgrade. USB
    // diagnostics can be unavailable after a USB/JTAG reset; apply at boot
    // rather than assuming an unacknowledged serial command was executed.
    // Later manual reductions must survive every subsequent restart.
    uint8_t upgraded = 0;
    if (nvs_get_u8(saved, "volume_v3", &upgraded) != ESP_OK || upgraded != 1) {
      if (nvs_set_i32(saved, "volume_db", 0) == ESP_OK &&
          nvs_set_u8(saved, "volume_v3", 1) == ESP_OK &&
          nvs_commit(saved) == ESP_OK)
        gain = 0;
      else
        ESP_LOGW("volume", "Volume upgrade could not be saved");
    }
#endif
    nvs_close(saved);
  }
  return std::min(gain,gain_ceiling);
}

esp_err_t set_volume(int db) {
  std::lock_guard<std::mutex> lock(volume_mutex);
  saved_volume = false;
  if (db < -50 || db > 0)
    return ESP_ERR_INVALID_ARG;
  db=std::min(db,gain_ceiling);
  // Ramp codec gain on the session task; audio DMA tasks never wait here.
  for (int gain = volume_db(); gain != db; gain = volume_db()) {
    auto result = apply_speaker_gain(gain + (db > gain ? 1 : -1));
    if (result != ESP_OK)
      return result;
    vTaskDelay(pdMS_TO_TICKS(1));
  }
  refresh_speaker_gain_register();
  nvs_handle_t saved;
  if (nvs_open("pikoo", NVS_READWRITE, &saved) == ESP_OK) {
    int32_t prior = 0;
    saved_volume =
        (nvs_get_i32(saved, "volume_db", &prior) == ESP_OK && prior == db) ||
        (nvs_set_i32(saved, "volume_db", db) == ESP_OK &&
         nvs_commit(saved) == ESP_OK);
    nvs_close(saved);
  }
  return ESP_OK;
}
bool volume_saved() { return saved_volume.load(); }
} // namespace board
