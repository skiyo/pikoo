// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstdint>
#include <cstring>
#include <map>
#include <string>

// Host fixture for the two-slot family store. No files or hardware involved.
using nvs_handle_t = unsigned;
enum nvs_open_mode_t { NVS_READONLY, NVS_READWRITE };
enum { ESP_OK, ESP_ERR_NVS_NOT_FOUND, ESP_FAIL };
namespace fixture {
inline std::map<std::string, std::string> blobs;
inline int current = -1;
inline bool read_error = false, fail_selector = false;
inline unsigned writes = 0;
inline std::string failed_key;
}
inline int nvs_flash_init_partition(const char *) { return ESP_OK; }
inline int nvs_open_from_partition(const char *, const char *, nvs_open_mode_t,
                                   nvs_handle_t *h) {
  *h = 1;
  return ESP_OK;
}
inline void nvs_close(nvs_handle_t) {}
inline int nvs_commit(nvs_handle_t) { return ESP_OK; }
inline int nvs_erase_key(nvs_handle_t, const char *key) {
  return fixture::blobs.erase(key) ? ESP_OK : ESP_ERR_NVS_NOT_FOUND;
}
inline int nvs_get_u8(nvs_handle_t, const char *, uint8_t *slot) {
  if (fixture::read_error) return ESP_FAIL;
  if (fixture::current < 0) return ESP_ERR_NVS_NOT_FOUND;
  *slot = fixture::current;
  return ESP_OK;
}
inline int nvs_set_u8(nvs_handle_t, const char *, uint8_t slot) {
  ++fixture::writes;
  if (fixture::fail_selector) return ESP_FAIL;
  fixture::current = slot;
  return ESP_OK;
}
inline int nvs_get_blob(nvs_handle_t, const char *key, void *buf, size_t *size) {
  auto it = fixture::blobs.find(key);
  if (it == fixture::blobs.end()) return ESP_ERR_NVS_NOT_FOUND;
  auto &s = it->second;
  if (buf && *size < s.size()) return ESP_FAIL;
  *size = s.size();
  if (buf) std::memcpy(buf, s.data(), *size);
  return ESP_OK;
}
inline int nvs_set_blob(nvs_handle_t, const char *key, const void *buf, size_t size) {
  ++fixture::writes;
  if (key == fixture::failed_key) return ESP_FAIL;
  fixture::blobs[key] = std::string(static_cast<const char *>(buf), size);
  return ESP_OK;
}
