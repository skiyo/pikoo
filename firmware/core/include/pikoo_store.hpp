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
    Drain,
    Compact
  };
  explicit StoreOp(Mode m) : mode(m) {}
  Mode mode;
  std::string key, type, term, base, previous, clear;
  std::vector<int> scores;
  std::vector<std::string> rows, erase;
  int offset = 0, total = 0, limit = 5;
  int bytes = 0, facts = 0, episodes = 0;
  bool unfinished = false, offer = false, staged = false, uncertain = false;
  long long day = 0;
  // Each queue has its own budget. Neither holds an original JPEG.
  static constexpr int DraftLimit = 32;
  static constexpr size_t DraftKiB = 128;
  static constexpr int Budget = 1536 * 1024;
  static constexpr size_t TransferLimit = 2 * 1024 * 1024;
};
using MemoryStore = std::function<bool(StoreOp &)>;
int rank_record(const std::string &payload, const std::string &term, int mode);
bool validate_store_row(const std::string &row, int sequence);
struct SearchText {
  std::string title, goal, haystack, keywords;
  long long stamp = 0;
  int sequence = 0;
  bool photo = false, unfinished = false, completed = false;
};
bool search_text(const std::string &, SearchText &);
int search_score(const SearchText &, const std::string &);
enum class DrainFailure { None, Busy, Full, Rejected, Uncertain };
class SqlMemory {
  DrainFailure failure_ = DrainFailure::None;
  sqlite3 *db_ = nullptr;
  std::string logical_;
  bool stage(const StoreOp &);
  bool drain();
  std::vector<SearchText> index_;
  bool indexed_ = false, overflow_ = false;
  bool candidates(StoreOp &);
  bool write(const StoreOp &, DrainFailure *failure=nullptr);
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
  void release_index() {
    std::vector<SearchText>().swap(index_);
    indexed_ = overflow_ = false;
  }
  DrainFailure drain_failure() const { return failure_; }
  bool pending() const { return !logical_.empty(); }
  bool run(StoreOp &);
};
} // namespace pikoo
