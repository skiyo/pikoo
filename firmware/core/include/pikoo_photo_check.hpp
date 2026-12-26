// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_files.hpp"
#include <cstdint>

namespace pikoo {
// One uncertain publication. A matching card can be rechecked, never
// written to again. This is diagnostic only: a remount retires the old
// generation, confirmations and any pending link to an experience.
class PhotoCheck {
 public:
  enum Result { Skip, Verified, Missing };
  void remember(uint64_t card, const FileEntry &file) {
    if (!card || !file.id || file.kind!=FileKind::Photo || file.seal.size()!=64) return;
    card_=card;
    file_=file;
  }
  void clear() { card_=0; file_={}; }
  Result check(uint64_t card, FileService &files) {
    if (!card_ || card!=card_) return Skip;
    std::string bytes;
    const bool ok=files.read(file_,bytes);
    clear();
    return ok ? Verified : Missing;
  }
 private:
  uint64_t card_=0;
  FileEntry file_;
};
} // namespace pikoo
