// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
namespace pikoo {
// Local receipts only wake the inactivity clock. They are not wire messages.
class PlaybackActivity {
  std::atomic<bool> pending_{false};
public:
  void mark() { pending_.store(true); }
  bool consume() { return pending_.exchange(false); }
};

// Live transports PCM as standard padded Base64. Only use this fast path
// for audio. Decode in one pass into the existing PCM scratch, with no
// allocations. Do not expose a partially decoded block to playback.
inline constexpr char PcmDigits[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
// Reuse a sender-owned packet. The event identifier is generated locally
// from the board ID, boot ID and sequence. No user text enters this path.
inline bool pcm_packet(std::string &packet, std::string_view id,
                       const int16_t *pcm, size_t samples) {
  packet.clear();
  if (!pcm || !samples || samples > 960 || id.size() >= 80 ||
      id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") != id.npos)
    return false;
  packet = R"({"type":"session.input_audio.append")";
  if (!id.empty()) {
    packet += R"(,"event_id":")";
    packet += id;
    packet += '"';
  }
  packet += R"(,"audio":")";
  const auto offset = packet.size();
  const size_t bytes = samples * sizeof(*pcm);
  packet.resize(offset + (bytes + 2) / 3 * 4 + 2);
  char *out = packet.data() + offset;
  auto *src = reinterpret_cast<const unsigned char *>(pcm);
  for (size_t i = 0; i < bytes; i += 3) {
    const unsigned a = src[i], b = i + 1 < bytes ? src[i + 1] : 0;
    const unsigned c = i + 2 < bytes ? src[i + 2] : 0;
    *out++ = PcmDigits[a >> 2];
    *out++ = PcmDigits[((a & 3) << 4) | (b >> 4)];
    *out++ = i + 1 < bytes ? PcmDigits[((b & 15) << 2) | (c >> 6)] : '=';
    *out++ = i + 2 < bytes ? PcmDigits[c & 63] : '=';
  }
  *out++ = '"';
  *out = '}';
  return true;
}

inline constexpr auto pcm_lookup() {
  std::array<uint8_t, 256> lut{};
  for (auto &entry : lut) entry = 255;
  for (uint8_t i = 0; i < 64; ++i) lut[uint8_t(PcmDigits[i])] = i;
  return lut;
}

inline int decode_pcm_block(unsigned char *out, size_t space, size_t *written,
                            const unsigned char *src, size_t n) {
  static constexpr auto table = pcm_lookup();
  *written = 0;
  if (!n || n % 4) return -1;
  const unsigned padding = (src[n - 1] == '=') + (src[n - 2] == '=');
  const size_t size = n / 4 * 3 - padding;
  if (space < size) return -1;
  const size_t end = padding ? n - 4 : n;
  for (size_t i = 0; i < end; i += 4) {
    const unsigned a = table[src[i]], b = table[src[i + 1]];
    const unsigned c = table[src[i + 2]], d = table[src[i + 3]];
    if ((a | b | c | d) > 63) return -1;
    *out++ = (a << 2) | (b >> 4);
    *out++ = (b << 4) | (c >> 2);
    *out++ = (c << 6) | d;
  }
  if (padding) {
    const unsigned a = table[src[end]], b = table[src[end + 1]];
    const unsigned c = padding == 1 ? table[src[end + 2]] : 0;
    if (src[n - 1] != '=' || (a | b | c) > 63 ||
        (padding == 1 ? (c & 3) : (b & 15))) return -1;
    *out++ = (a << 2) | (b >> 4);
    if (padding == 1) *out = (b << 4) | (c >> 2);
  }
  *written = size;
  return 0;
}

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
