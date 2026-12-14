// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <algorithm>
#include <cstddef>

namespace pikoo {
// IDF 5.5.5 maps each page's start, but may copy up to one full page
// from an unaligned address. The following logical page can be elsewhere
// after wear levelling moves its spare sector. FatFS uses 512-byte sectors.
constexpr std::size_t FlashPage = 4096;

template <typename Transfer>
int transfer_wl_pages(std::size_t address, std::size_t length, Transfer transfer) {
  std::size_t offset = 0;
  while (offset < length) {
    const auto at = address + offset;
    const auto count = std::min(length - offset, FlashPage - at % FlashPage);
    const int result = transfer(at, offset, count);
    if (result)
      return result;
    offset += count;
  }
  return 0;
}
} // namespace pikoo
