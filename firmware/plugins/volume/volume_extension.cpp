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
  int gain = DefaultSpeakerGain;
  nvs_handle_t saved;
  if (nvs_open("pikoo", NVS_READONLY, &saved) == ESP_OK) {
    int32_t level = gain;
    if (nvs_get_i32(saved, "volume_db", &level) == ESP_OK && level >= -50 &&
        level <= 0)
      gain = level;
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
