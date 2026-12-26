// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "ov5640.hpp"
#include "pikoo_photo_target.hpp"
#include <atomic>
#include <mutex>
#include <utility>

namespace pikoo::camera {
struct Snapshot {
  std::shared_ptr<const uint8_t> jpeg;
  std::shared_ptr<const PhotoTarget> target;
  uint64_t frame = 0, down = 0;
  long long captured = 0;
  size_t bytes = 0;
  uint32_t call = 0, lens = 0, card = 0, serial = 0;
  uint16_t width = 0, height = 0;
};

// Display publishes only after the final DMA fence. The input task owns
// held_, never waits for a transfer, and never holds decoded pixels.
class Snapshots {
 public:
  void publish(uint32_t lens, const Image *image) {
    std::lock_guard<std::mutex> lock(mutex_);
    const bool invalid = !lens || !image || !image->wire_order || !image->at ||
        (image->jpeg && (!image->bytes || image->bytes > PreviewJpegBytes ||
         !((image->width==224 && image->height==168) ||
           (image->width==320 && image->height==240)) ||
         image->jpeg_width != image->width || image->jpeg_height != image->height));
    if (invalid || !image->jpeg) {
      // A slot miss makes this frame unsavable. It cannot invalidate a
      // different, already frozen image, unlike a failed transfer.
      if (invalid || (visible_.lens && visible_.lens != lens)) ++generation_;
      visible_ = {};
      return;
    }
    if (visible_.lens && lens != visible_.lens) ++generation_;
    visible_.lens = lens;
    visible_.frame = image->at;
    visible_.jpeg = image->jpeg;
    visible_.bytes = image->bytes;
    visible_.width = image->jpeg_width;
    visible_.height = image->jpeg_height;
  }
  void cancel() { held_ = {}; }
  void down(uint64_t now, uint32_t call, uint32_t lens, uint32_t card,
            std::shared_ptr<const PhotoTarget> target, long long stamp) {
    cancel();
    failure = "frame";
    if (!card) { failure = "card"; return; }
    if (pending_) { failure = "busy"; return; }
    std::unique_lock<std::mutex> guard(mutex_,std::try_to_lock);
    if (!guard || !lens || !call || visible_.lens != lens ||
        !visible_.jpeg || now < visible_.frame || now-visible_.frame >= 1000) return;
    held_ = visible_;
    version_ = generation_;
    held_.call = call;
    held_.card = card;
    held_.down = now;
    held_.target = std::move(target);
    held_.captured = stamp >= 1700000000 ? stamp : 0;
  }
  // Short press already debounced by ThreeKeys. Duration describes physical
  // release, not the end of the 25 ms release qualification window.
  Snapshot release(uint32_t call, uint32_t lens, uint32_t card, unsigned duration) {
    Snapshot s = std::move(held_);
    cancel();
    if (!s.jpeg) return {};
    failure = "invalidated";
    if (duration < 25 || duration >= 1000 || !card || card != s.card ||
        !lens || s.lens != lens || s.call != call || generation_ != version_ ||
        pending_) return {};
    if (!++serial_) ++serial_;
    pending_ = s.serial = serial_;
    return s;
  }
  bool complete(uint32_t serial) {
    return serial && pending_.compare_exchange_strong(serial,0);
  }
  uint32_t pending() const { return pending_; }
  const char *failure = "none"; // input task only
 private:
  std::mutex mutex_;
  Snapshot visible_, held_;
  uint32_t serial_ = 0, version_ = 0;
  std::atomic<uint32_t> generation_{0}, pending_{0};
};
} // namespace pikoo::camera
