// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string_view>
namespace pikoo {
// Local receipts only wake the inactivity clock. They are not wire messages.
class PlaybackActivity {
  std::atomic<bool> pending_{false};
public:
  void mark() { pending_.store(true); }
  bool consume() { return pending_.exchange(false); }
};

// 4096 Base64 characters decode into 3072 bytes, an integral number of
// 16-bit samples. Bound the whole message before presenting any PCM.
template <class Decode>
size_t decode_audio(std::string_view b64, size_t limit, int16_t *pcm,
                    size_t capacity, Decode decode) {
  if (!pcm || b64.empty() || b64.size() > limit || b64.size() % 4) return 0;
  size_t bytes = 0;
  while (!b64.empty()) {
    const size_t n = b64.size() > 4096 ? 4096 : b64.size();
    const bool last = n == b64.size();
    auto block = b64.substr(0, n);
    if (!last && block.find('=') != block.npos) return 0;
    size_t written = 0;
    if (decode(reinterpret_cast<unsigned char *>(pcm) + bytes, capacity - bytes,
               &written, reinterpret_cast<const unsigned char *>(block.data()), n) ||
        written > capacity - bytes || (!last && written != 3072)) return 0;
    bytes += written;
    b64.remove_prefix(n);
  }
  return bytes % 2 ? 0 : bytes;
}
} // namespace pikoo
