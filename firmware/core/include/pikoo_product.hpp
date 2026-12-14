// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstddef>
#include <string>
namespace pikoo {
// A finished manuscript has no task label, destination or command.
struct WorkProduct {
  std::string title, body;
  static constexpr std::size_t Limit = 8192;
};
} // namespace pikoo
