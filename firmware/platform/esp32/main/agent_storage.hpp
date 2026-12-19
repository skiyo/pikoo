// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_agent.hpp"
#include <cstdint>
#include <functional>
#include <string>

namespace pikoo {
bool load_agent_config(AgentConfig &out);
bool save_wifi_profiles(const WifiProfiles &profiles);
bool provision_agent(const std::string &payload);
bool forget_agent_credentials();
bool start_memory(FamilyStore &store);
bool run_memory(StoreOp &);
// Mount-time NVS work from the external SD stack. A timeout does not
// cancel an in-flight operation. Its captures must own their storage.
bool mount_flash_io(std::function<bool()> operation);
bool queue_photo_memory(StoreOp &&);
bool poll_photo_memory(bool &);
uint64_t compact_when_idle();
bool legacy_for_migration(std::string &);
bool init_family_store(FamilyStore &store);
bool write_family_snapshot(const std::string &snapshot);
bool recover_family_snapshot(const std::string &snapshot);
bool import_family_snapshot(FamilyStore &store, const std::string &snapshot);
}
