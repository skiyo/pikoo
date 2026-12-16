// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "pikoo_backend.hpp"
#include <string_view>

namespace pikoo {
std::string visual_question(const std::string &transcript);
// Append a reviewed JPEG to the JSON prefix. No full-size Base64 buffer.
// Every non-final block contains complete triples, so only the last is padded.
struct JpegBody {
  const uint8_t *data = nullptr;
  size_t size = 0;
  static constexpr size_t MaxBytes = 256 * 1024;
  static constexpr std::string_view Tail = "\"}]}]}";
  bool valid() const { return data && size && size <= MaxBytes; }
  size_t extra_bytes() const { return 4 * ((size + 2) / 3) + Tail.size(); }

  template <class Write> bool write(Write send) const {
    if (!valid()) return false;
    static constexpr char alphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char bytes[1024];
    size_t used = 0;
    for (size_t i = 0; i < size; i += 3) {
      const uint32_t triple = (uint32_t(data[i]) << 16) |
          (i + 1 < size ? uint32_t(data[i+1]) << 8 : 0) |
          (i + 2 < size ? data[i+2] : 0);
      bytes[used++] = alphabet[triple >> 18];
      bytes[used++] = alphabet[(triple >> 12) & 63];
      bytes[used++] = i + 1 < size ? alphabet[(triple >> 6) & 63] : '=';
      bytes[used++] = i + 2 < size ? alphabet[triple & 63] : '=';
      if (used == sizeof(bytes) || i + 3 >= size) {
        if (!send(std::string_view(bytes, used))) return false;
        used = 0;
      }
    }
    return send(Tail);
  }
};
HttpRequest vision_request(const AgentConfig &config, uint32_t id,
                           uint64_t deadline, const std::string &question);
bool decode_vision(const HttpResult &, VisionResult &);
std::string vision_answer(const HttpResult &result);
} // namespace pikoo
