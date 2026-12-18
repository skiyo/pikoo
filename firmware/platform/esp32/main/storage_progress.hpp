// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_store.hpp"
#include <cstdint>

namespace pikoo {
// Only the SQLite worker modifies retry state. A zero deadline means
// no timed wake. Session still gates all drains on foreground activity.
class DrainRetry {
  unsigned attempts_ = 0;
public:
  uint64_t after(DrainFailure failure, uint64_t at) {
    constexpr unsigned waits[] = {250, 1000, 3000};
    if (failure == DrainFailure::None) attempts_ = 0;
    if (failure != DrainFailure::Busy || attempts_ == 3) return 0;
    return at + waits[attempts_++];
  }
};
} // namespace pikoo
