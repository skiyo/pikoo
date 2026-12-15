// SPDX-License-Identifier: Apache-2.0
// Offline state snapshots for tools/render-eyes.py.
#include "pikoo_eyes.hpp"
#include <array>
#include <cmath>
#include <exception>
#include <fstream>
#include <string>

using namespace pikoo::eyes;

int main(int argc, char **argv) {
  if (argc != 5 || std::string(argv[1]) != "--snapshot")
    return 2;
  int state;
  double ms;
  try {
    std::size_t end;
    state = std::stoi(argv[2], &end);
    if (argv[2][end] || state < 0 || state >= StateCount)
      return 2;
    ms = std::stod(argv[3], &end);
    if (argv[3][end] || !std::isfinite(ms) || ms < 0 || ms > 1e12)
      return 2;
  } catch (const std::exception &) {
    return 2;
  }

  std::array<uint16_t, EyePixels * 2> pixels{};
  Animator animator;
  const auto pose = animator.update({static_cast<State>(state), ms, 42, .3f});
  for (int side = 0; side < 2; ++side)
    if (!render_fast(pose, side, pixels.data() + side * EyePixels, EyePixels))
      return 1;

  std::ofstream file(argv[4], std::ios::binary);
  if (!file)
    return 1;
  file << "P6\n" << 2 * Width << " " << Height << "\n255\n";
  for (int y = 0; y < Height; ++y)
    for (int side = 0; side < 2; ++side)
      for (int x = 0; x < Width; ++x) {
        const auto v = pixels[side * EyePixels + y * Width + x];
        const char rgb[] = {char((v >> 11) * 255 / 31),
                            char(((v >> 5) & 63) * 255 / 63),
                            char((v & 31) * 255 / 31)};
        file.write(rgb, sizeof(rgb));
      }
  file.close();
  return file ? 0 : 1;
}
