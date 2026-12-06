// Waveshare ESP32-S3-AUDIO-Board v1.1 microSD, wired for one-bit SDMMC.
#include "audio_board_sd.hpp"
#include "driver/sdmmc_host.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"

namespace board {
namespace {
constexpr char mount_path[] = "/sdcard";
sdmmc_card_t *card = nullptr;
} // namespace

esp_err_t sd_unmount() {
  if (!card)
    return ESP_OK;
  // The ESP-IDF unmount call frees the card handle even if unregister fails.
  auto *mounted = card;
  card = nullptr;
  return esp_vfs_fat_sdcard_unmount(mount_path, mounted);
}

esp_err_t sd_mount(uint64_t &capacity_bytes) {
  capacity_bytes = 0;
  if (card && sdmmc_get_status(card) != ESP_OK) {
    const auto status = sd_unmount();
    if (status != ESP_OK)
      return status;
  }
  if (!card) {
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.width = 1;
    slot.clk = GPIO_NUM_40;
    slot.cmd = GPIO_NUM_42;
    slot.d0 = GPIO_NUM_41;
    slot.d1 = slot.d2 = slot.d3 = GPIO_NUM_NC;
    slot.cd = slot.wp = GPIO_NUM_NC;

    esp_vfs_fat_mount_config_t config{};
    config.max_files = 1;
    config.format_if_mount_failed = false;
    const auto status =
        esp_vfs_fat_sdmmc_mount(mount_path, &host, &slot, &config, &card);
    if (status != ESP_OK)
      return status;
  }
  capacity_bytes = uint64_t(card->csd.capacity) * card->csd.sector_size;
  return ESP_OK;
}
} // namespace board
