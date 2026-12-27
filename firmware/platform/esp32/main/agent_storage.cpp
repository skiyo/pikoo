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

namespace {
// Only a USB configuration change needs a second slot. The config blob selects
// the committed book so power loss cannot pair new keys with the wrong profiles.
std::mutex secret_lock;
int active_book = -1;
constexpr size_t BookLimit = 3072;
const char *book_name(int slot) { return slot ? "wifi1" : "wifi0"; }

int selector(const cJSON *root) {
  const auto *v = field(root, "_wifi_slot");
  if (!v) return -1; // original inline format
  if (!cJSON_IsNumber(v) || (v->valuedouble != 0 && v->valuedouble != 1))
    return -2;
  return v->valueint;
}
bool read_book(Handle &h, int slot, WifiProfiles &book) {
  auto raw = h.blob(book_name(slot), BookLimit);
  AgentConfig config;
  std::string error;
  bool ok = decode_config(raw, config, error);
  if (ok) {
    auto o = parse(raw);
    ok = cJSON_IsArray(field(field(o.get(), "wifi"), "networks"));
  }
  mbedtls_platform_zeroize(raw.data(), raw.size());
  if (ok) book = std::move(config.networks);
  return ok;
}
bool write_book(Handle &h, int slot, const WifiProfiles &book) {
  auto o = object();
  if (!o || !cJSON_AddNumberToObject(o.get(), "version", 1)) return false;
  auto node = cJSON_AddObjectToObject(o.get(), "wifi");
  auto items = node ? cJSON_AddArrayToObject(node, "networks") : nullptr;
  if (!items || book.size() > MaxNetworks) return false;
  for (auto &p : book) {
    auto entry = object();
    if (!p.valid() || !entry ||
        !cJSON_AddStringToObject(entry.get(), "ssid", p.ssid.c_str()) ||
        !cJSON_AddStringToObject(entry.get(), "password", p.password.c_str()) ||
        !cJSON_AddItemToArray(items, entry.get())) return false;
    entry.release();
  }
  auto raw = json(o.get());
  std::string error;
  AgentConfig check;
  bool ok = raw.size() <= BookLimit && decode_config(raw, check, error) &&
            check.networks.size() == book.size() && h.save(book_name(slot), raw);
  mbedtls_platform_zeroize(raw.data(), raw.size());
  return ok;
}
bool install_config(Handle &h, cJSON *o, const WifiProfiles &book, int previous) {
  int next = previous == 0 ? 1 : 0;
  cJSON_DeleteItemFromObjectCaseSensitive(o, "wifi");
  if (!cJSON_AddNumberToObject(o, "_wifi_slot", next)) return false;
  auto raw = json(o);
  std::string error;
  AgentConfig check;
  bool ok = decode_config(raw, check, error) && write_book(h, next, book) &&
            h.save("config", raw);
  mbedtls_platform_zeroize(raw.data(), raw.size());
  if (ok) {
    // Disable old in-memory writers until boot loads the new configuration.
    active_book = -1;
    if (nvs_erase_key(h.value, book_name(1 - next)) == ESP_OK)
      nvs_commit(h.value);
  }
  return ok;
}
} // namespace

bool load_agent_config(AgentConfig &out) {
  std::lock_guard<std::mutex> guard(secret_lock);
  active_book = -1;
  Handle h;
  if (!init_secrets() || !h.open(SecretPartition, Write)) return false;
  auto raw = h.blob("config", AgentConfig::Limit);
  std::string error;
  bool ok = decode_config(raw, out, error);
  auto o = ok ? parse(raw) : object();
  mbedtls_platform_zeroize(raw.data(), raw.size());
  if (!ok || !o) return false;
  int slot = selector(o.get());
  if (slot == -1) {
    // On migration failure the original credentials still work. Retry at boot.
    if (install_config(h, o.get(), out.networks, -1)) active_book = 0;
  } else {
    out.networks.clear();
    if (slot >= 0 && read_book(h, slot, out.networks)) active_book = slot;
    // A damaged list must never revive a forgotten SSID from another slot.
  }
  return true;
}
bool save_wifi_profiles(const WifiProfiles &book) {
  std::lock_guard<std::mutex> guard(secret_lock);
  Handle h;
  return active_book >= 0 && h.open(SecretPartition, Write) &&
         write_book(h, active_book, book);
}
static bool patch_agent(cJSON *root, const cJSON *patch, const AgentConfig &config) {
  auto *agent = cJSON_GetObjectItemCaseSensitive(root, "agent");
  if (!agent) {
    agent = cJSON_AddObjectToObject(root, "agent");
    if (!agent || !cJSON_AddStringToObject(agent, "name", config.name.c_str()) ||
        !cJSON_AddStringToObject(agent, "language", config.language.c_str()))
      return false;
  }
  for (auto p = patch->child; p; p = p->next) {
    if (!p->string || !cJSON_IsString(p) || !*p->valuestring ||
        field(patch, p->string) != p)
      return false;
    const std::string key(p->string);
    if (key != "name" && key != "language" && key != "timezone" &&
        key != "pronunciation" && key != "pronunciation_en" &&
        key != "city" && key != "country" && key != "instructions" &&
        key != "profile")
      return false;
    cJSON_DeleteItemFromObjectCaseSensitive(agent, p->string);
    if (!cJSON_AddStringToObject(agent, p->string, p->valuestring)) return false;
  }
  return true;
}

static bool replace_search(cJSON *root, const cJSON *patch) {
  // Replace the entire service. A new host must never inherit credentials,
  // an extraction URL or a routing override from the previous one.
  if (text(patch, "url").empty() || text(patch, "api_key").empty() ||
      (field(patch, "enabled") && !cJSON_IsTrue(field(patch, "enabled"))))
    return false;
  for (auto p = patch->child; p; p = p->next) {
    if (!p->string || field(patch, p->string) != p) return false;
    const std::string key(p->string);
    if (key != "protocol" && key != "url" && key != "api_key" &&
        key != "model" && key != "enabled" && key != "direct" &&
        key != "extract_url") return false;
  }
  Json copy(cJSON_Duplicate(patch, true), cJSON_Delete);
  if (!copy) return false;
  cJSON_DeleteItemFromObjectCaseSensitive(root, "search");
  if (field(root, "search") || !cJSON_AddItemToObject(root, "search", copy.get())) return false;
  copy.release();
  return true;
}

// Muted USB maintenance, using versionless envelopes that older boards reject.
// Validate the whole merged configuration before touching private NVS.
static bool patch_config(const cJSON *patch, bool search) {
  if (!cJSON_IsObject(patch) || !patch->child) return false;
  std::lock_guard<std::mutex> guard(secret_lock);
  Handle h;
  if (!init_secrets() || !h.open(SecretPartition, Write)) return false;
  auto raw = h.blob("config", AgentConfig::Limit);
  AgentConfig config;
  std::string error;
  auto root = decode_config(raw, config, error) ? parse(raw) : Json(nullptr, cJSON_Delete);
  mbedtls_platform_zeroize(raw.data(), raw.size());
  if (!root || selector(root.get()) < -1) return false;
  if (!(search ? replace_search(root.get(), patch) : patch_agent(root.get(), patch, config)))
    return false;
  raw = json(root.get());
  bool ok = decode_config(raw, config, error) && h.save("config", raw);
  mbedtls_platform_zeroize(raw.data(), raw.size());
  return ok;
}

bool provision_agent(const std::string &payload) {
  if (payload.size() > AgentConfig::Limit || payload.find("\\u0000") != payload.npos)
    return false;
  auto o = parse(payload);
  if (!o || field(o.get(), "_wifi_slot")) return false;
  if (auto patch = field(o.get(), "agent_patch"))
    return cJSON_GetArraySize(o.get()) == 1 && patch_config(patch, false);
  if (auto patch = field(o.get(), "search_patch"))
    return cJSON_GetArraySize(o.get()) == 1 && patch_config(patch, true);
  AgentConfig config;
  std::string error;
  if (!decode_config(payload, config, error)) return false;
  std::lock_guard<std::mutex> guard(secret_lock);
  Handle h;
  if (!init_secrets() || !h.open(SecretPartition, Write)) return false;
  auto old = h.blob("config", AgentConfig::Limit);
  if (old.empty() && !missing(h, "config")) return false;
  auto prev = parse(old);
  if (!old.empty() && !prev) return false;
  // A Markdown overlay can omit facts held only on the device. Plain JSON
  // provisioning still replaces settings. Explicit empty strings clear them.
  if (auto keep = field(o.get(), "_keep_agent_defaults")) {
    auto *target = cJSON_GetObjectItemCaseSensitive(o.get(), "agent");
    if (!cJSON_IsTrue(keep) || !cJSON_IsObject(target)) return false;
    cJSON_DeleteItemFromObjectCaseSensitive(o.get(), "_keep_agent_defaults");
    const auto *prior = field(prev.get(), "agent");
    for (auto key : {"profile", "city", "country", "timezone"}) {
      const auto *v = field(prior, key);
      if (!field(target, key) && v &&
          (!cJSON_IsString(v) || !cJSON_AddStringToObject(target, key, v->valuestring)))
        return false;
    }
  }
  int slot = selector(prev.get());
  // An explicit array replaces the list. A legacy single entry only updates
  // that network. A USB edit of just the services preserves the phone's list.
  if (!field(field(o.get(), "wifi"), "networks")) {
    WifiProfiles book;
    if (slot >= 0) {
      if (!read_book(h, slot, book)) return false;
    } else if (!old.empty()) {
      AgentConfig legacy;
      if (slot != -1 || !decode_config(old, legacy, error)) return false;
      book = std::move(legacy.networks);
    }
    if (!config.networks.empty() && !prefer_network(book, config.networks[0]))
      return false;
    config.networks = std::move(book);
  }
  mbedtls_platform_zeroize(old.data(), old.size());
  return install_config(h, o.get(), config.networks, slot);
}
bool forget_agent_credentials() {
  std::lock_guard<std::mutex> guard(secret_lock);
  Handle h;
  if (!init_secrets() || !h.open(SecretPartition, Write)) return false;
  active_book = -1;
  for (const char *key : {"config", "credentials", "wifi0", "wifi1"}) {
    auto r = nvs_erase_key(h.value, key);
    if (r != ESP_OK && r != ESP_ERR_NVS_NOT_FOUND) return false;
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
      nvs_open_from_partition(DataPartition, Namespace, NVS_READONLY, &h.value);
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
