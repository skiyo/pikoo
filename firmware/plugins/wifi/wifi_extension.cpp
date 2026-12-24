// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#include "wifi_extension.hpp"
#include "esp_check.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_wifi.h"
#include <atomic>
#include <cstring>
#include <ctime>

#include "esp_timer.h"
#include "mbedtls/platform_util.h"
#include <mutex>
#if PIKOO_WIFI_SETUP
#include "esp_http_server.h"
#include "esp_random.h"
#include "lwip/sockets.h"
#include "portal.hpp"
#include "portal_page.hpp"
#endif

namespace pikoo::wifi {
namespace {
constexpr char Tag[] = "wifi_extension";
std::mutex radio;
Profiles book;
std::atomic<size_t> saved_count{0};
std::atomic<bool> running{false}, has_ip{false}, setup_mode{false};
std::atomic<bool> failed{false}, got_ip{false}, scan_done{false}, phone{false};
std::atomic<uint32_t> promotion_failures{0};
std::atomic<uint64_t> retry_order_at{0};
std::atomic<bool> dirty_order{false};
unsigned retries_left = 0;
void clear_order_retry() {
  retry_order_at = 0;
  retries_left = 0;
  dirty_order = false;
}
void record_roam(const WifiProfile &profile) {
  // Only reorder an existing, just verified network. A failed save of
  // new credentials from the phone must still leave the old list intact.
  if (book.saved.front().ssid == profile.ssid) return;
  if (book.remember(profile)) {
    clear_order_retry();
    return;
  }
  ++promotion_failures;
  if (!prefer_network(book.saved, profile)) return;
  dirty_order = true;
  retries_left = 3;
  retry_order_at = 0;
}
bool configured = false, event_loop_ready = false, sntp_initialized = false;
// Owned by the station state machine under radio. DNS is usable only after
// association and DHCP. A lost first SNTP packet can otherwise consume almost
// the whole 20 s call budget before lwIP retries.
uint64_t clock_fallback_at = 0;
void stop_clock() {
  clock_fallback_at = 0;
  if (sntp_initialized) esp_netif_sntp_deinit();
  sntp_initialized = false;
}
void start_clock(const char *server) {
  esp_sntp_config_t sntp = ESP_NETIF_SNTP_DEFAULT_CONFIG(server);
  sntp.wait_for_sync = false;
  sntp_initialized = esp_netif_sntp_init(&sntp) == ESP_OK;
  if (!sntp_initialized)
    ESP_LOGW(Tag, "Could not initialize network time");
}
#if PIKOO_CAMERA_COMPANION
void check_clock(uint64_t now, bool valid) {
  if (valid) clock_fallback_at = 0;
  if (!clock_fallback_at || now < clock_fallback_at || !has_ip) return;
  stop_clock();
  start_clock("ntp.aliyun.com");
}
#endif
esp_netif_t *station = nullptr;
Disconnected on_disconnect = nullptr;
enum class Phase { Off, Connecting, Online, Gap, Scanning, Retry, Portal };
Phase phase = Phase::Off;
uint64_t deadline = 0;
WifiProfiles attempts;
size_t current = 0;
bool preferred = false;
#if PIKOO_WIFI_SETUP
#include "portal_server.inc"
Portal portal;
Setup setup;
SetupScreen card;
Scan nearby;
esp_netif_t *hotspot = nullptr;
#endif
uint64_t ms() { return esp_timer_get_time() / 1000; }

// The event loop never performs NVS, scan or connection work. In particular,
// a rejected password while roaming is not loss of an established Live link.
void on_event(void *, esp_event_base_t base, int32_t id, void *) {
  if (!running)
    return;
  if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP)
    got_ip = true;
  if (base != WIFI_EVENT)
    return;
  if (id == WIFI_EVENT_STA_DISCONNECTED) {
    failed = true;
    if (has_ip.exchange(false) && !setup_mode)
      on_disconnect();
  } else if (id == WIFI_EVENT_SCAN_DONE)
    scan_done = true;
#if PIKOO_WIFI_SETUP
  else if (id == WIFI_EVENT_AP_STACONNECTED)
    phone = true;
  else if (id == WIFI_EVENT_AP_STADISCONNECTED)
    phone = false;
#endif
}
void clear_events() {
  failed = false;
  got_ip = false;
  scan_done = false;
}
bool set_profile(const WifiProfile &p) {
  wifi_config_t cfg{};
  memcpy(cfg.sta.ssid, p.ssid.data(), p.ssid.size());
  memcpy(cfg.sta.password, p.password.data(), p.password.size());
  cfg.sta.threshold.authmode =
      p.password.empty() ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;
  cfg.sta.pmf_cfg.capable = true;
  cfg.sta.scan_method = WIFI_FAST_SCAN;
  cfg.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
  auto r = esp_wifi_set_config(WIFI_IF_STA, &cfg);
  mbedtls_platform_zeroize(&cfg, sizeof cfg);
  return r == ESP_OK;
}
bool join(const WifiProfile &p) {
  clear_events();
  return set_profile(p) && esp_wifi_connect() == ESP_OK;
}
bool associated(const WifiProfile &p) {
  wifi_ap_record_t ap{};
  esp_netif_ip_info_t ip{};
  return esp_wifi_sta_get_ap_info(&ap) == ESP_OK &&
         p.ssid == reinterpret_cast<const char *>(ap.ssid) &&
         ((ap.authmode == WIFI_AUTH_OPEN) == p.password.empty()) &&
         esp_netif_get_ip_info(station, &ip) == ESP_OK && ip.ip.addr;
}
void stop_scan() {
  if (phase == Phase::Scanning) {
    esp_wifi_scan_stop();
    esp_wifi_clear_ap_list();
  }
}
bool scan(uint64_t now) {
  wifi_scan_config_t cfg{};
  cfg.scan_time.active.min = 40;
  cfg.scan_time.active.max = 100;
  scan_done = false;
  if (esp_wifi_scan_start(&cfg, false) != ESP_OK)
    return false;
  phase = Phase::Scanning;
  deadline = now + 4000;
  return true;
}
Scan records() {
  Scan result;
  uint16_t count = 0;
  if (esp_wifi_scan_get_ap_num(&count) == ESP_OK) {
    // Drain the driver list one AP at a time, including weak saved networks
    // beyond the first page in a crowded building.
    for (unsigned n = 0; n < count; ++n) {
      wifi_ap_record_t ap{};
      if (esp_wifi_scan_get_ap_record(&ap) != ESP_OK)
        break;
      if (!ap.ssid[0])
        continue;
      std::string name(reinterpret_cast<const char *>(ap.ssid));
      bool secured = ap.authmode != WIFI_AUTH_OPEN;
      if (setup_mode) {
        if (result.size() >= 24)
          break;
      } else if (std::none_of(
                     book.saved.begin(), book.saved.end(), [&](const auto &p) {
                       return p.ssid == name && !p.password.empty() == secured;
                     }))
        continue;
      if (std::none_of(result.begin(), result.end(), [&](const auto &p) {
            return p.name == name && p.secured == secured;
          }))
        result.push_back({std::move(name), secured, ap.rssi});
    }
  }
  esp_wifi_clear_ap_list();
  return result;
}
void retry(uint64_t now) {
  attempts.clear();
  phase = Phase::Retry;
  deadline = now + 3000;
}
void try_next(uint64_t now) {
  if (current >= attempts.size()) {
    retry(now);
    return;
  }
  phase = Phase::Connecting;
  deadline = now + (book.saved.size() > 1 ? 4500 : 12000);
  if (!join(attempts[current]))
    failed = true;
}
void first(uint64_t now) {
  preferred = true;
  attempts = {book.saved.front()};
  current = 0;
  try_next(now);
}
void station_tick(uint64_t now) {
  switch (phase) {
  case Phase::Online:
    if (!has_ip) {
      stop_clock();
      retry(now);
    }
#if PIKOO_CAMERA_COMPANION
    else if (clock_fallback_at)
      check_clock(now, std::time(nullptr) >= 1700000000);
#endif
    break;
  case Phase::Connecting:
    if (failed.exchange(false) || now >= deadline) {
      esp_wifi_disconnect();
      phase = Phase::Gap;
      deadline = now + 160;
    } else if (got_ip.exchange(false) && associated(attempts[current])) {
      has_ip = true;
      if (failed) {
        has_ip = false;
        break;
      }
      phase = Phase::Online;
      start_clock("time.cloudflare.com");
#if PIKOO_CAMERA_COMPANION
      // Also allow for existing build directories with a longer IDF jitter.
      unsigned grace_ms = 1600;
#ifdef CONFIG_LWIP_SNTP_MAXIMUM_STARTUP_DELAY
      grace_ms += CONFIG_LWIP_SNTP_MAXIMUM_STARTUP_DELAY;
#endif
      clock_fallback_at = now + (sntp_initialized ? grace_ms : 250);
#endif
      record_roam(attempts[current]);
      attempts.clear();
    }
    break;
  case Phase::Gap:
    if (now < deadline)
      break;
    if (preferred && book.saved.size() > 1) {
      if (!scan(now))
        retry(now);
    } else {
      ++current;
      try_next(now);
    }
    break;
  case Phase::Scanning:
    if (scan_done.exchange(false)) {
      attempts = alternatives(book.saved, records());
      preferred = false;
      current = 0;
      try_next(now);
    } else if (now >= deadline) {
      stop_scan();
      retry(now);
    }
    break;
  case Phase::Retry:
    if (now >= deadline)
      first(now);
    break;
  default:
    break;
  }
}
esp_err_t stop_radio() {
  running = false;
  bool up = has_ip.exchange(false);
  stop_scan();
  stop_clock();
  if (up)
    on_disconnect();
  attempts.clear();
  phase = Phase::Off;
  clear_events();
  auto r = esp_wifi_stop();
  set_profile({});
  return r;
}
#if PIKOO_WIFI_SETUP
#include "setup.inc"
#endif
} // namespace
void initialize(WifiProfiles profiles, Save store) {
  std::lock_guard<std::mutex> lock(radio);
  clear_order_retry();
  book = {std::move(profiles), store};
  saved_count = book.saved.size();
}
size_t count() { return saved_count; }
esp_err_t configure(Disconnected disconnected) {
  std::lock_guard<std::mutex> lock(radio);
  if (configured)
    return ESP_OK;
  if (!disconnected)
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

  auto result = esp_wifi_set_storage(WIFI_STORAGE_RAM);
  if (result == ESP_OK)
    result = esp_wifi_set_mode(WIFI_MODE_STA);
  if (result == ESP_OK)
    result = esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event,
                                        nullptr);
  if (result == ESP_OK) {
    result = esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event,
                                        nullptr);
    if (result != ESP_OK)
      esp_event_handler_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event);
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
  std::lock_guard<std::mutex> lock(radio);
  if (!configured || setup_mode)
    return ESP_ERR_INVALID_STATE;
  if (enabled == running)
    return ESP_OK;
  if (!enabled) {
    auto result = stop_radio();
    if (result == ESP_OK && dirty_order && retries_left)
      retry_order_at = ms()+250;
    return result;
  }
  retry_order_at = 0;
  if (book.saved.empty())
    return ESP_ERR_INVALID_STATE;
  ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA), Tag, "station mode");
  ESP_RETURN_ON_ERROR(esp_wifi_start(), Tag, "start station");
  running = true;
  esp_wifi_set_ps(WIFI_PS_NONE);
  first(ms());
  return ESP_OK;
}
uint32_t promotion_errors() { return promotion_failures; }
bool promotion_pending() { return dirty_order; }
uint64_t promotion_deadline() { return retry_order_at; }
void poll(uint64_t now) {
  if (!running && (!retry_order_at || now<retry_order_at)) return;
  // Radio teardown joins the driver on the sender. Session will observe
  // its completion notification, so it must not queue behind that join.
  std::unique_lock<std::mutex> lock(radio, std::try_to_lock);
  if (!lock) return;
  if (!running) {
    if (!dirty_order || !retries_left || !retry_order_at || now<retry_order_at) return;
    if (book.store && book.store(book.saved)) clear_order_retry();
    else {
      ++promotion_failures;
      --retries_left;
      retry_order_at = retries_left ? now+(retries_left==2 ? 1000 : 3000) : 0;
    }
    return;
  }
#if PIKOO_WIFI_SETUP
  if (setup_mode) {
    setup_tick(now);
    return;
  }
#endif
  station_tick(now);
}
#if PIKOO_WIFI_SETUP
bool start_setup(uint64_t now) {
  std::lock_guard<std::mutex> lock(radio);
  if (!configured || running || setup_mode)
    return false;
  retry_order_at = 0;
  if (open_hotspot(now))
    return true;
  close_hotspot();
  return false;
}
void end_setup() {
  std::lock_guard<std::mutex> lock(radio);
  if (setup_mode)
    close_hotspot();
}
bool setting_up() { return setup_mode; }
SetupScreen setup_screen() {
  std::lock_guard<std::mutex> lock(radio);
  auto result = card;
  result.step = setup.complete ? 2 : (phone ? 1 : 0);
  if (result.step)
    result.password.clear();
  return result;
}
#endif
bool radio_running() { return running; }
bool connected() { return running && !setup_mode && has_ip; }
int rssi() {
  wifi_ap_record_t ap{};
  return connected() && esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? ap.rssi : 0;
}
} // namespace pikoo::wifi
