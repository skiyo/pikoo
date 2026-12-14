// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#include "agent_storage.hpp"
#include "mbedtls/platform_util.h"
#include "nvs_flash.h"
#include "esp_log.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <mutex>

namespace pikoo {
namespace {
constexpr char SecretPartition[] = "agent_secret";
constexpr char DataPartition[] = "agent_data";
constexpr char Namespace[] = "edge";
constexpr auto ReadOnly = NVS_READONLY;
constexpr auto Write = NVS_READWRITE;

struct Handle {
  nvs_handle_t value = 0;
  ~Handle() {
    if (value)
      nvs_close(value);
  }
  bool open(const char *part, nvs_open_mode_t mode) {
    return nvs_open_from_partition(part, Namespace, mode, &value) == ESP_OK;
  }
  std::string blob(const char *key, size_t limit) {
    size_t size = 0;
    if (nvs_get_blob(value, key, nullptr, &size) != ESP_OK || !size ||
        size > limit)
      return {};
    std::string result(size, '\0');
    return nvs_get_blob(value, key, result.data(), &size) == ESP_OK
               ? result
               : std::string{};
  }
  bool save(const char *key, const std::string &payload) {
    return nvs_set_blob(value, key, payload.data(), payload.size()) == ESP_OK &&
           nvs_commit(value) == ESP_OK;
  }
};

bool init_secrets() {
  return nvs_flash_init_partition(SecretPartition) == ESP_OK;
}

// Keep the original JSON slots and one-byte selector readable by v2 firmware.
// Metadata belongs to the slot, so staging B never invalidates committed A.
std::mutex storage_lock;
struct Seal {
  uint32_t version = 0x504b3031u;
  uint32_t generation = 0, size = 0, checksum = 0;
};
static_assert(sizeof(Seal) == 16);
uint32_t crc32(const std::string &data) {
  uint32_t crc = ~0u;
  for (unsigned char c : data) {
    crc ^= c;
    for (int i = 0; i < 8; ++i)
      crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1)));
  }
  return ~crc;
}
std::string seal(const std::string &data, uint32_t gen) {
  Seal meta;
  meta.generation = gen;
  meta.size = data.size();
  meta.checksum = crc32(data) ^ gen;
  return std::string(reinterpret_cast<const char *>(&meta), sizeof meta);
}
struct Current {
  uint8_t slot = 0;
  uint32_t generation = 0;
  bool first = false;
  std::string data;
};
bool missing(Handle &h, const char *key) {
  size_t length = 0;
  return nvs_get_blob(h.value, key, nullptr, &length) == ESP_ERR_NVS_NOT_FOUND;
}
bool read_current(Handle &h, Current &c) {
  const auto r = nvs_get_u8(h.value, "current", &c.slot);
  if (r == ESP_ERR_NVS_NOT_FOUND) {
    // Only A can be staged by an interrupted first write. Never guess
    // between two slots or walk backwards after a committed deletion.
    if (!missing(h, "b") || !missing(h, "b_meta")) return false;
    if (missing(h, "a")) return true;
    c.first = true;
    c.slot = 0;
  } else if (r != ESP_OK || c.slot > 1) return false;
  c.data = h.blob(c.slot ? "b" : "a", FamilyStore::Capacity);
  if (c.data.empty()) return false;
  auto key = c.slot ? "b_meta" : "a_meta";
  if (missing(h, key)) return true; // validated legacy JSON
  auto bytes = h.blob(key, sizeof(Seal));
  if (bytes.size() != sizeof(Seal)) return false;
  Seal meta;
  memcpy(&meta, bytes.data(), sizeof meta);
  c.generation = meta.generation;
  return c.generation && (!c.first || c.generation == 1) &&
         bytes == seal(c.data, c.generation);
}
bool select_slot(Handle &h, uint8_t slot) {
  return nvs_set_u8(h.value, "current", slot) == ESP_OK &&
         nvs_commit(h.value) == ESP_OK;
}
bool commit_slot(Handle &h, const std::string &snapshot, uint8_t slot, uint32_t generation) {
  if (snapshot.empty() || snapshot.size() > FamilyStore::Capacity || !generation)
    return false;
  auto key = slot ? "b" : "a";
  auto meta = slot ? "b_meta" : "a_meta";
  const auto check = seal(snapshot, generation);
  return h.save(meta, check) && h.save(key, snapshot) &&
         h.blob(key, FamilyStore::Capacity) == snapshot &&
         h.blob(meta, sizeof(Seal)) == check && select_slot(h, slot);
}
} // namespace

bool load_agent_config(AgentConfig &out) {
  Handle h;
  if (!init_secrets() || !h.open(SecretPartition, ReadOnly))
    return false;
  auto payload = h.blob("config", AgentConfig::Limit);
  std::string error;
  const bool ok = decode_config(payload, out, error);
  mbedtls_platform_zeroize(payload.data(), payload.size());
  return ok;
}
bool provision_agent(const std::string &payload) {
  AgentConfig config;
  std::string error;
  if (!decode_config(payload, config, error))
    return false;
  Handle h;
  return init_secrets() && h.open(SecretPartition, Write) &&
         h.save("config", payload);
}
bool forget_agent_credentials() {
  Handle h;
  if (!init_secrets() || !h.open(SecretPartition, Write))
    return false;
  for (const char *key : {"config", "credentials"}) {
    auto r = nvs_erase_key(h.value, key);
    if (r != ESP_OK && r != ESP_ERR_NVS_NOT_FOUND)
      return false;
  }
  return nvs_commit(h.value) == ESP_OK;
}

#ifdef ESP_PLATFORM
bool legacy_for_migration(std::string &out) {
  std::lock_guard<std::mutex> lock(storage_lock);
  if (nvs_flash_init_partition(DataPartition) != ESP_OK)
    return false;
  Handle h;
  auto err =
      nvs_open_from_partition(DataPartition, Namespace, ReadOnly, &h.value);
  if (err == ESP_ERR_NVS_NOT_FOUND) {
    out.clear();
    return true;
  }
  Current c;
  if (err != ESP_OK || !read_current(h, c))
    return false;
  out = std::move(c.data);
  return true;
}
#endif
bool init_family_store(FamilyStore &store) {
  std::lock_guard<std::mutex> lock(storage_lock);
  Handle h;
  Current c;
  if (nvs_flash_init_partition(DataPartition) != ESP_OK ||
      !h.open(DataPartition, Write) || !read_current(h, c)) return false;
  return c.data.empty() || store.load(c.data);
}

bool write_family_snapshot(const std::string &snapshot) {
  std::lock_guard<std::mutex> lock(storage_lock);
  Handle h;
  Current c;
  if (!h.open(DataPartition, Write) || !read_current(h, c)) return false;
  if (c.first) {
    FamilyStore check(write_family_snapshot);
    if (!check.load(c.data) || !select_slot(h, c.slot)) return false;
  }
  return commit_slot(h, snapshot, c.data.empty() ? 0 : (c.slot ^ 1), c.generation + 1);
}

bool recover_family_snapshot(const std::string &snapshot) {
  FamilyStore check(write_family_snapshot);
  if (!check.load(snapshot)) return false;
  std::lock_guard<std::mutex> lock(storage_lock);
  Handle h;
  if (nvs_flash_init_partition(DataPartition) != ESP_OK || !h.open(DataPartition, Write))
    return false;
  uint8_t active = 0;
  auto r = nvs_get_u8(h.value, "current", &active);
  if (r != ESP_OK && r != ESP_ERR_NVS_NOT_FOUND) return false;
  // Explicit USB recovery alone may replace an untrusted selector.
  // Preserve the previously selected bytes for a private forensic backup.
  return commit_slot(h, check.snapshot(), active == 1 ? 0 : 1, 1);
}

bool import_family_snapshot(FamilyStore &store, const std::string &snapshot) {
  FamilyStore test(write_family_snapshot);
  return test.load(snapshot) && write_family_snapshot(test.snapshot()) &&
         store.load(test.snapshot());
}
} // namespace pikoo
