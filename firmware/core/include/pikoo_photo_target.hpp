// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstdint>
#include <string>

namespace pikoo {
// Published by the memory coordinator. A shutter never performs a lookup,
// creates an episode, or falls back to the most recent topic.
struct PhotoTarget {
  std::string id;
  unsigned revision = 0;
  uint64_t turn = 0, policy = 0;
};
} // namespace pikoo
