// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace board::lcd147 {
extern const uint8_t photo_font[] asm("_binary_pikoo_photo_font_bin_start");

inline const uint8_t *photo_glyph(uint32_t cp) {
  constexpr uint32_t blocks[][2] = {{0x20, 0xff}, {0x2000, 0x206f},
      {0x3000, 0x303f}, {0x3400, 0x4dbf}, {0x4e00, 0x9fff}, {0xff00, 0xffef}};
  size_t index = 0;
  for (const auto &block : blocks) {
    if (cp >= block[0] && cp <= block[1])
      return photo_font + 32 * (index + cp - block[0]);
    index += block[1] - block[0] + 1;
  }
  return photo_font + 32 * ('?' - 0x20);
}

struct PhotoText {
  struct Glyph { int16_t x, y; uint32_t code; };
  std::array<Glyph, 170> glyphs{};
  size_t count = 0;

  PhotoText(std::string_view value, int width, int height) {
    constexpr int left = 14, top = 48, line = 21;
    int x = left, y = top;
    bool truncated = false;
    for (size_t pos = 0; pos < value.size();) {
      const auto byte = static_cast<uint8_t>(value[pos++]);
      uint32_t cp = byte;
      if (byte >= 0x80) {
        const int length = byte >= 0xf0 ? 4 : byte >= 0xe0 ? 3 : byte >= 0xc2 ? 2 : 1;
        cp = length > 1 ? byte & ((1 << (7 - length)) - 1) : '?';
        for (int j = 1; j < length; ++j) {
          if (pos == value.size() || (uint8_t(value[pos]) & 0xc0) != 0x80) {
            cp = '?';
            break;
          }
          cp = (cp << 6) | (uint8_t(value[pos++]) & 0x3f);
        }
      }
      if (cp == '\r')
        continue;
      if (cp == '\n' || x + (cp < 256 ? 8 : 16) > width - left) {
        x = left;
        y += line;
      }
      if (count >= glyphs.size() || y + 16 > height - 8) {
        truncated = true;
        break;
      }
      if (cp != '\n') {
        glyphs[count++] = {int16_t(x), int16_t(y), cp};
        x += cp < 256 ? 8 : 16;
      }
    }
    if (truncated && count)
      glyphs[count - 1].code = 0x2026;
  }

  void draw(uint16_t *strip, int width, int y, int rows, uint16_t color) const {
    for (size_t i = 0; i < count; ++i) {
      const auto &glyph = glyphs[i];
      if (glyph.y + 16 <= y || glyph.y >= y + rows)
        continue;
      const auto bits = photo_glyph(glyph.code);
      for (int row = 0; row < 16; ++row) {
        const int line = glyph.y + row - y;
        if (line < 0 || line >= rows)
          continue;
        for (int col = 0; col < (glyph.code < 256 ? 8 : 16) &&
                          glyph.x + col < width; ++col) {
          if (bits[row * 2 + col / 8] & (0x80 >> (col % 8)))
            strip[line * width + glyph.x + col] = color;
        }
      }
    }
  }
};
} // namespace board::lcd147
