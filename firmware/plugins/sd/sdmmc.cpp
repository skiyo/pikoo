// One-bit SDMMC storage.
#include "sdmmc.hpp"
#include "hardware_profile.hpp"
#include "driver/sdmmc_host.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"

namespace board {
namespace {
constexpr char mount_path[] = "/sdcard";
sdmmc_card_t *card = nullptr;
} // namespace

uint64_t sd_card_hint() {
  if (!card) return 0;
  const auto &c=card->cid;
  return (uint64_t(uint32_t(c.serial))<<32) | (uint64_t(c.mfg_id&255)<<24) |
         (uint64_t(c.revision&255)<<16) | uint16_t(c.date);
}
bool sd_present() { return card && sdmmc_get_status(card) == ESP_OK; }
uint64_t sd_free_bytes() {
  uint64_t total = 0, free = 0;
  return esp_vfs_fat_info(mount_path, &total, &free) == ESP_OK ? free : 0;
}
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
    slot.clk = static_cast<gpio_num_t>(pikoo::hardware::Sd.clk);
    slot.cmd = static_cast<gpio_num_t>(pikoo::hardware::Sd.cmd);
    slot.d0 = static_cast<gpio_num_t>(pikoo::hardware::Sd.d0);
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
