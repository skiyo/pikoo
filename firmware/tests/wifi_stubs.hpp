// SPDX-License-Identifier: Apache-2.0
// Minimal deterministic IDF double. No sockets, interfaces, Flash or audio.
#pragma once
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <map>
#include <netinet/in.h>
#include <string>
#include <vector>
#include <sys/socket.h>

#define CONFIG_LWIP_IPV6 1
#define PIKOO_CAMERA_COMPANION 1
#define PIKOO_DRIVER_JD9853 1
#define PIKOO_HAS_BUTTON 1
#define PIKOO_HAS_WIFI 1
using esp_err_t = int;
using esp_netif_t = int;
using esp_event_base_t = int;
enum {
  ESP_OK,
  ESP_FAIL,
  ESP_ERR_INVALID_ARG,
  ESP_ERR_INVALID_STATE,
  ESP_ERR_NO_MEM,
  WIFI_MODE_STA,
  WIFI_MODE_APSTA,
  WIFI_STORAGE_RAM,
  WIFI_PS_NONE,
  WIFI_FAST_SCAN,
  WIFI_IF_STA,
  WIFI_IF_AP,
  WIFI_AUTH_OPEN,
  WIFI_AUTH_WPA2_PSK,
  WPA3_SAE_PWE_BOTH,
  WIFI_EVENT,
  IP_EVENT,
  ESP_EVENT_ANY_ID,
  WIFI_EVENT_STA_DISCONNECTED,
  WIFI_EVENT_AP_STACONNECTED,
  WIFI_EVENT_AP_STADISCONNECTED,
  WIFI_EVENT_SCAN_DONE,
  IP_EVENT_STA_GOT_IP,
  HTTP_GET,
  HTTP_POST,
  HTTPD_400_BAD_REQUEST
};
#define ESP_RETURN_ON_ERROR(val, tag, msg)                                     \
  do {                                                                         \
    (void)tag;                                                                 \
    if ((val) != ESP_OK)                                                       \
      return ESP_FAIL;                                                         \
  } while (0)
#define ESP_LOGW(tag, ...) ((void)tag)
struct wifi_init_config_t {
  int static_rx_buf_num = 10, rx_ba_win = 6;
};
#define WIFI_INIT_CONFIG_DEFAULT()                                             \
  wifi_init_config_t {}
struct wifi_config_t {
  struct {
    uint8_t ssid[32], password[64];
    int scan_method, sae_pwe_h2e;
    struct {
      int authmode;
    } threshold;
    struct {
      bool capable;
    } pmf_cfg;
  } sta;
  struct {
    uint8_t ssid[32], password[64];
    int ssid_len, max_connection, channel, authmode;
  } ap;
};
struct wifi_scan_config_t {
  struct {
    struct {
      int min, max;
    } active;
  } scan_time;
};
struct wifi_ap_record_t {
  char ssid[33];
  int authmode, rssi;
};
struct esp_netif_ip_info_t {
  struct {
    int addr;
  } ip;
};
namespace fake {
inline unsigned time_ms = 0, starts = 0, stops = 0, scans = 0, losses = 0,
                clock_starts = 0;
inline esp_netif_t net;
inline bool up = false, server = false, ip = true, fail_server = false;
inline int mode = 0;
inline wifi_config_t sta{}, ap{};
inline std::vector<std::string> joins;
inline std::vector<wifi_ap_record_t> visible;
inline wifi_ap_record_t linked{};
inline uint32_t local = 0xc0a80401u, peer = 0xc0a80402u;
inline bool v6 = false;
} // namespace fake
inline uint64_t esp_timer_get_time() { return uint64_t(fake::time_ms) * 1000; }
inline void esp_fill_random(void *p, size_t size) {
  assert(fake::up && fake::mode == WIFI_MODE_STA);
  static uint8_t v = 0;
  for (size_t i = 0; i < size; i++)
    static_cast<uint8_t *>(p)[i] = ++v;
}
inline int esp_netif_init() { return ESP_OK; }
inline int esp_event_loop_create_default() { return ESP_OK; }
inline esp_netif_t *esp_netif_create_default_wifi_sta() { return &fake::net; }
inline esp_netif_t *esp_netif_create_default_wifi_ap() { return &fake::net; }
inline int esp_netif_get_ip_info(esp_netif_t *, esp_netif_ip_info_t *info) {
  info->ip.addr = fake::ip;
  return ESP_OK;
}
inline int esp_event_handler_register(int, int,
                                      void (*)(void *, int, int32_t, void *),
                                      void *) {
  return ESP_OK;
}
inline void
esp_event_handler_unregister(int, int, void (*)(void *, int, int32_t, void *)) {
}
inline int esp_wifi_init(wifi_init_config_t *) { return ESP_OK; }
inline void esp_wifi_deinit() {}
inline int esp_wifi_set_storage(int s) {
  assert(s == WIFI_STORAGE_RAM);
  return ESP_OK;
}
inline int esp_wifi_set_mode(int s) {
  fake::mode = s;
  return ESP_OK;
}
inline int esp_wifi_set_config(int type, wifi_config_t *c) {
  (type == WIFI_IF_STA ? fake::sta : fake::ap) = *c;
  return ESP_OK;
}
inline int esp_wifi_start() {
  assert(!fake::up);
  if (fake::mode == WIFI_MODE_APSTA)
    assert(fake::ap.ap.authmode == WIFI_AUTH_WPA2_PSK &&
           fake::ap.ap.max_connection == 1 &&
           strlen(reinterpret_cast<char *>(fake::ap.ap.password)) == 16);
  ++fake::starts;
  fake::up = true;
  return ESP_OK;
}
inline int esp_wifi_stop() {
  ++fake::stops;
  fake::up = false;
  return ESP_OK;
}
inline void esp_wifi_set_ps(int) {}
inline int esp_wifi_connect() {
  assert(fake::up);
  auto name = reinterpret_cast<char *>(fake::sta.sta.ssid);
  fake::joins.emplace_back(name, strnlen(name, 32));
  return ESP_OK;
}
inline void esp_wifi_disconnect() {}
inline int esp_wifi_scan_start(wifi_scan_config_t *, bool blocking) {
  assert(fake::up && !blocking);
  ++fake::scans;
  return ESP_OK;
}
inline void esp_wifi_scan_stop() {}
inline int esp_wifi_scan_get_ap_num(uint16_t *p) {
  *p = fake::visible.size();
  return ESP_OK;
}
inline int esp_wifi_scan_get_ap_record(wifi_ap_record_t *p) {
  assert(!fake::visible.empty());
  *p = fake::visible.front();
  fake::visible.erase(fake::visible.begin());
  return ESP_OK;
}
inline void esp_wifi_clear_ap_list() { fake::visible.clear(); }
inline int esp_wifi_sta_get_ap_info(wifi_ap_record_t *p) {
  *p = fake::linked;
  return ESP_OK;
}
#define CONFIG_LWIP_SNTP_MAXIMUM_STARTUP_DELAY 500
namespace fake {
inline bool clock_active = false, reject_clock = false;
inline std::string clock_server;
}
struct esp_sntp_config_t {
  const char *server;
  bool wait_for_sync;
};
#define ESP_NETIF_SNTP_DEFAULT_CONFIG(x) {x,true}
inline int esp_netif_sntp_init(esp_sntp_config_t *config) {
  assert(!fake::clock_active && !config->wait_for_sync);
  ++fake::clock_starts;
  if (fake::reject_clock) return ESP_FAIL;
  fake::clock_server = config->server;
  fake::clock_active = true;
  return ESP_OK;
}
inline void esp_netif_sntp_deinit() {
  assert(fake::clock_active);
  fake::clock_active = false;
}
inline void mbedtls_platform_zeroize(void *dst, size_t n) { memset(dst, 0, n); }
using httpd_handle_t = int *;
struct httpd_req_t {
  void *user_ctx = nullptr;
  const char *uri = "/";
  int method = HTTP_GET;
  size_t content_len = 0, offset = 0;
  std::string body, reply;
  std::map<std::string, std::string> headers{{"Host", "192.168.4.1"},
                                             {"Origin", "http://192.168.4.1"}};
};
struct httpd_uri_t {
  const char *uri;
  int method;
  int (*handler)(httpd_req_t *);
  void *user_ctx;
};
struct httpd_config_t {
  int stack_size, max_open_sockets, max_resp_headers, recv_wait_timeout,
      send_wait_timeout;
  bool lru_purge_enable;
};
#define HTTPD_DEFAULT_CONFIG()                                                 \
  httpd_config_t {}
inline int httpd_start(httpd_handle_t *h, httpd_config_t *) {
  if (fake::fail_server)
    return ESP_FAIL;
  *h = &fake::net;
  fake::server = true;
  return ESP_OK;
}
inline void httpd_stop(httpd_handle_t) { fake::server = false; }
inline int httpd_register_uri_handler(httpd_handle_t, httpd_uri_t *) {
  return ESP_OK;
}
inline int httpd_req_get_hdr_value_str(httpd_req_t *r, const char *k, char *p,
                                       size_t n) {
  auto i = r->headers.find(k);
  if (i == r->headers.end() || i->second.size() >= n)
    return ESP_FAIL;
  strcpy(p, i->second.c_str());
  return ESP_OK;
}
inline int httpd_req_to_sockfd(httpd_req_t *) { return 0; }
inline int fake_addr(sockaddr *addr, uint32_t num) {
  if (fake::v6) {
    auto p = reinterpret_cast<sockaddr_in6 *>(addr);
    p->sin6_family = AF_INET6;
    auto bytes = p->sin6_addr.s6_addr;
    bytes[10] = bytes[11] = 255;
    auto be = htonl(num);
    memcpy(bytes + 12, &be, 4);
  } else {
    auto p = reinterpret_cast<sockaddr_in *>(addr);
    p->sin_family = AF_INET;
    p->sin_addr.s_addr = htonl(num);
  }
  return 0;
}
#define getsockname(fd, addr, n)                                               \
  ((void)(fd), (void)(n), fake_addr(addr, fake::local))
#define getpeername(fd, addr, n)                                               \
  ((void)(fd), (void)(n), fake_addr(addr, fake::peer))
inline void httpd_resp_set_hdr(httpd_req_t *, const char *, const char *) {}
inline void httpd_resp_set_type(httpd_req_t *, const char *) {}
inline int httpd_resp_send(httpd_req_t *r, const char *p, size_t n) {
  r->reply.assign(p, n);
  return ESP_OK;
}
inline int httpd_resp_sendstr(httpd_req_t *r, const char *p) {
  return httpd_resp_send(r, p, strlen(p));
}
inline int httpd_resp_send_err(httpd_req_t *, int, const char *) {
  return ESP_FAIL;
}
inline int httpd_req_recv(httpd_req_t *r, char *dst, size_t n) {
  n = std::min<size_t>(n, 5);
  memcpy(dst, r->body.data() + r->offset, n);
  r->offset += n;
  return int(n);
}
