// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace pikoo::live_media {
// Live downsamples the private 224x168 copy in place. USB self-tests also
// exercise larger rasters. An audio-only peer never needs any of these.
struct VideoLayout {
  size_t rgb, yuv, nal;
  constexpr size_t bytes() const { return rgb + yuv + nal; }
  static constexpr VideoLayout for_size(unsigned w, unsigned h) {
    if ((w != 128 && w != 224 && w != 320) || h != w * 3 / 4)
      return {};
    const auto planes = size_t(w) * h * 3 / 2;
    return {size_t(std::max(w, 224u)) * std::max(h, 168u) * 2,
            planes, std::max(planes, size_t(32768))};
  }
};

template<class Storage>
struct VideoWorkspace {
  VideoLayout capacity{};
  uint8_t *bars = nullptr, *yuv = nullptr, *nal = nullptr;
  VideoWorkspace() = default;
  VideoWorkspace(const VideoWorkspace &) = delete;
  VideoWorkspace &operator=(const VideoWorkspace &) = delete;
  ~VideoWorkspace() { reset(); }
  void reset() {
    if (nal) Storage::release(nal, capacity.nal);
    if (yuv) Storage::release(yuv, capacity.yuv);
    if (bars) Storage::release(bars, capacity.rgb);
    bars = yuv = nal = nullptr;
    capacity = {};
  }
  bool prepare(unsigned w, unsigned h) {
    reset();
    capacity = VideoLayout::for_size(w, h);
    if (!capacity.rgb) return false;
    // Separate, fallible allocations tolerate a fragmented external heap.
    bars = Storage::allocate(capacity.rgb);
    if (bars) yuv = Storage::allocate(capacity.yuv);
    if (yuv) nal = Storage::allocate(capacity.nal);
    if (nal) return true;
    reset();
    return false;
  }
};
} // namespace pikoo::live_media
