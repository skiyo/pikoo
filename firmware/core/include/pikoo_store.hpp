// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <functional>
#include <string>
#include <vector>

struct sqlite3;
namespace pikoo {
// Owned messages only. Neither cJSON references nor callbacks into the
// session cross the storage queue.
struct StoreOp {
  enum Mode {
    Base,
    Facts,
    Search,
    Named,
    Identity,
    Duplicate,
    Entry,
    Episodes,
    Statistics,
    Check,
    QuickCheck,
    Apply,
    Export,
    Restore,
    Compact
  };
  explicit StoreOp(Mode m) : mode(m) {}
  Mode mode;
  std::string key, type, term, base, previous, clear;
  std::vector<std::string> rows, erase;
  int offset = 0, total = 0, limit = 5;
  int bytes = 0, facts = 0, episodes = 0;
  bool unfinished = false, offer = false;
  long long day = 0;
  static constexpr int Budget = 1536 * 1024;
  static constexpr size_t TransferLimit = 2 * 1024 * 1024;
};
using MemoryStore = std::function<bool(StoreOp &)>;
int rank_record(const std::string &payload, const std::string &term, int mode);
bool validate_store_row(const std::string &row, int sequence);
class SqlMemory {
  sqlite3 *db_ = nullptr;
  bool write(const StoreOp &);
  bool load_backup(const std::string &, bool initial);
  bool read(StoreOp &);
  bool maintain();

public:
  SqlMemory() = default;
  SqlMemory(const SqlMemory &) = delete;
  SqlMemory &operator=(const SqlMemory &) = delete;
  ~SqlMemory();
  // New DB creation is allowed only during an explicitly staged migration.
  bool open(const char *path, bool initialize, const std::string &legacy = {});
  bool run(StoreOp &);
};
} // namespace pikoo
