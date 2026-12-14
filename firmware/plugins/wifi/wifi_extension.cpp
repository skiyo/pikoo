// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#include "wifi_extension.hpp"
#include "esp_check.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_wifi.h"
#include <atomic>
#include <cstring>

namespace pikoo::wifi {
namespace {
constexpr char Tag[] = "wifi_extension";
std::atomic<bool> running{false}, has_ip{false};
bool configured = false;
bool event_loop_ready = false;
esp_netif_t *station = nullptr;
bool sntp_initialized = false;
Disconnected on_disconnect = nullptr;

void on_event(void *, esp_event_base_t base, int32_t id, void *) {
  if (!running)
    return;
  if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP)
    has_ip = true;
  else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    has_ip = false;
    on_disconnect();
    if (running)
      esp_wifi_connect();
  }
}
} // namespace

esp_err_t configure(const std::string &ssid, const std::string &password,
                    Disconnected disconnected) {
  if (configured)
    return ESP_OK;
  if (ssid.empty() || ssid.size() > 32 || password.size() > 63 || !disconnected)
    return ESP_ERR_INVALID_ARG;
  ESP_RETURN_ON_ERROR(esp_netif_init(), Tag, "initialize network interfaces");
  if (!event_loop_ready) {
    ESP_RETURN_ON_ERROR(esp_event_loop_create_default(), Tag,
                        "create event loop");
    event_loop_ready = true;
  }
  if (!station) {
    station = esp_netif_create_default_wifi_sta();
    if (!station)
      return ESP_ERR_NO_MEM;
  }
  wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
  // Keep enough static RX buffers for the full block-ack window. The S3
  // default window is six. Four extra buffers tie up ~6 KiB of DMA memory
  // for the lifetime of the driver, even while the radio is stopped.
  constexpr int rx_floor = 6;
  if (init.static_rx_buf_num > rx_floor && init.rx_ba_win <= rx_floor)
    init.static_rx_buf_num = rx_floor;
  ESP_RETURN_ON_ERROR(esp_wifi_init(&init), Tag, "initialize station");
  wifi_config_t config{};
  memcpy(config.sta.ssid, ssid.data(), ssid.size());
  memcpy(config.sta.password, password.data(), password.size());
  auto result = esp_wifi_set_storage(WIFI_STORAGE_RAM);
  if (result == ESP_OK)
    result = esp_wifi_set_mode(WIFI_MODE_STA);
  if (result == ESP_OK)
    result = esp_wifi_set_config(WIFI_IF_STA, &config);
  if (result == ESP_OK)
    result = esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED,
                                        on_event, nullptr);
  if (result == ESP_OK) {
    result = esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event,
                                        nullptr);
    if (result != ESP_OK)
      esp_event_handler_unregister(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED,
                                   on_event);
  }
  if (result != ESP_OK) {
    esp_wifi_deinit();
    return result;
  }
  on_disconnect = disconnected;
  configured = true;
  return ESP_OK;
}

esp_err_t set_enabled(bool enabled) {
  if (!configured)
    return ESP_ERR_INVALID_STATE;
  if (enabled == running)
    return ESP_OK;
  has_ip = false;
  if (!enabled) {
    running = false;
    if (sntp_initialized) {
      esp_netif_sntp_deinit();
      sntp_initialized = false;
    }
    on_disconnect();
    return esp_wifi_stop();
  }
  ESP_RETURN_ON_ERROR(esp_wifi_start(), Tag, "start station");
  running = true;
  esp_wifi_set_ps(WIFI_PS_NONE);
  const auto status = esp_wifi_connect();
  if (status != ESP_OK) {
    set_enabled(false);
    return status;
  }
  esp_sntp_config_t sntp = ESP_NETIF_SNTP_DEFAULT_CONFIG("time.cloudflare.com");
  sntp_initialized = esp_netif_sntp_init(&sntp) == ESP_OK;
  if (!sntp_initialized)
    ESP_LOGW(Tag, "Could not initialize network time");
  return ESP_OK;
}

bool radio_running() { return running; }
bool connected() { return running && has_ip; }
int rssi() {
  wifi_ap_record_t ap{};
  return connected() && esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? ap.rssi : 0;
}
} // namespace pikoo::wifi
