// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string_view>

namespace board::lcd147 {
// QR version 3-L, byte mode, one block, mask 0. Both payloads are short
// printable ASCII generated on device. No image allocation or network service.
struct SetupCode {
  static constexpr int Side = 29;
  std::array<uint32_t, Side> rows{};
  bool dark(int x, int y) const {
    return x >= 0 && y >= 0 && x < Side && y < Side && (rows[y] & (1u << x));
  }
  static uint8_t multiply(uint8_t x, uint8_t y) {
    unsigned a = x, p = 0;
    for (; y; y >>= 1) {
      if (y & 1)
        p ^= a;
      a = (a << 1) ^ ((a & 128) ? 0x11du : 0u);
    }
    return uint8_t(p);
  }
  bool encode(std::string_view payload) {
    rows.fill(0);
    if (payload.empty() || payload.size() > 53)
      return false;
    std::array<uint8_t, 70> data{};
    unsigned bit = 0;
    auto put = [&](unsigned value, int n) {
      for (int i = n - 1; i >= 0; --i, ++bit)
        data[bit / 8] |= ((value >> i) & 1u) << (7 - bit % 8);
    };
    put(4, 4);
    put(payload.size(), 8);
    for (auto c : payload)
      put(uint8_t(c), 8);
    put(0, 4);
    const int padding = (440 - bit) / 8;
    for (int i = 0; i < padding; ++i)
      put(i % 2 ? 0x11 : 0xec, 8);
    // Reed-Solomon remainder over GF(256).
    std::array<uint8_t, 16> gen{1};
    uint8_t root = 1;
    for (int i = 0; i < 15; ++i) {
      for (int j = i + 1; j > 0; --j)
        gen[j] ^= multiply(root, gen[j - 1]);
      root = multiply(root, 2);
    }
    for (int i = 0; i < 55; ++i) {
      auto factor = data[i] ^ data[55];
      for (int j = 0; j < 15; ++j)
        data[55 + j] =
            (j < 14 ? data[56 + j] : 0) ^ multiply(factor, gen[j + 1]);
    }
    std::array<uint32_t, Side> reserved{};
    auto fixed = [&](int x, int y, bool on) {
      if (x < 0 || y < 0 || x >= Side || y >= Side)
        return;
      const uint32_t b = 1u << x;
      reserved[y] |= b;
      if (on)
        rows[y] |= b;
      else
        rows[y] &= ~b;
    };
    for (int i = 0; i < Side; ++i) {
      fixed(i, 6, i % 2 == 0);
      fixed(6, i, i % 2 == 0);
    }
    for (int k = 0; k < 3; ++k)
      for (int i = -4; i <= 4; ++i)
        for (int j = -4; j <= 4; ++j) {
          int r = std::max(std::abs(i), std::abs(j));
          fixed((k == 1 ? 25 : 3) + i, (k == 2 ? 25 : 3) + j, r != 4 && r != 2);
        }
    for (int i = -2; i <= 2; ++i)
      for (int j = -2; j <= 2; ++j)
        fixed(22 + i, 22 + j, std::max(std::abs(i), std::abs(j)) != 1);
    for (int i = 0; i < 15; ++i) {
      bool b = (0x77c4 >> i) & 1;
      if (i < 8) {
        fixed(8, i < 6 ? i : i + 1, b);
        fixed(28 - i, 8, b);
      } else {
        fixed(i == 8 ? 7 : 14 - i, 8, b);
        fixed(8, 14 + i, b);
      }
    }
    fixed(8, 21, true);
    bit = 0;
    bool up = true;
    for (int col = Side - 1; col > 0; col -= 2, up = !up) {
      if (col == 6)
        --col;
      for (int i = 0; i < Side; ++i) {
        int y = up ? Side - 1 - i : i;
        for (int x = col; x > col - 2; --x) {
          if (reserved[y] & (1u << x))
            continue;
          bool b = bit < 560 && (data[bit / 8] & (128u >> (bit % 8)));
          if (b != ((x + y) % 2 == 0))
            rows[y] |= 1u << x;
          ++bit;
        }
      }
    }
    return bit == 567;
  }
};
} // namespace board::lcd147
