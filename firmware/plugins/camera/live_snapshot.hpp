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
    limit_ = image->burst_limit;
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
    std::unique_lock<std::mutex> guard(mutex_,std::try_to_lock);
    if (!guard || !lens || !call || visible_.lens != lens ||
        !visible_.jpeg || now < visible_.frame || now-visible_.frame >= 1000) return;
    held_ = visible_;
    held_limit_ = limit_;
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
        !lens || s.lens != lens || s.call != call || generation_ != version_) return {};
    failure = "busy";
    if (pending()>=held_limit_) return {};
    do { ++serial_; } while (!serial_ || contains(serial_));
    for (auto &ticket : tickets_) {
      // Only input allocates tickets. Session can only release one.
      if (ticket.load()) continue;
      ticket = s.serial = serial_;
      const auto count = pending();
      if (count>peak_) peak_=count;
      return s;
    }
    return {};
  }

  // Single producer (input) / single consumer (SD). No filesystem locks,
  // heap allocation or copying JPEG data on the button path. Outstanding
  // tickets also cover the active write and not-yet-consumed receipts.
  bool submit(Snapshot &&s) {
    const unsigned pos = write_.load(std::memory_order_relaxed);
    const unsigned next=(pos+1)%queue_.size();
    if (!s.jpeg || !s.serial || !contains(s.serial) ||
        next==read_.load(std::memory_order_acquire)) return false;
    queue_[pos] = std::move(s);
    write_.store(next,std::memory_order_release);
    return true;
  }
  bool take(Snapshot &s) {
    const unsigned pos = read_.load(std::memory_order_relaxed);
    if (pos==write_.load(std::memory_order_acquire)) return false;
    s = std::move(queue_[pos]);
    read_.store((pos+1)%queue_.size(),std::memory_order_release);
    return true;
  }
  bool complete(uint32_t serial) {
    if (!serial) return false;
    for (auto &ticket : tickets_) {
      auto expected = serial;
      if (ticket.compare_exchange_strong(expected,0)) return true;
    }
    return false;
  }
  unsigned pending() const {
    unsigned n = 0;
    for (auto &ticket : tickets_) if (ticket.load()) ++n;
    return n;
  }
  unsigned peak() const { return peak_; }
  const char *failure = "none"; // input task only
 private:
  std::mutex mutex_;
  Snapshot visible_, held_;
  uint32_t serial_ = 0, version_ = 0;
  static constexpr unsigned Burst = JpegPool::Burst;
  bool contains(uint32_t serial) const {
    for (auto &ticket : tickets_) if (ticket.load()==serial) return true;
    return false;
  }
  uint8_t limit_ = 0, held_limit_ = 0;
  std::atomic<uint32_t> generation_{0};
  std::array<std::atomic<uint32_t>,Burst> tickets_{};
  std::atomic<unsigned> write_{0}, read_{0}, peak_{0};
  std::array<Snapshot,Burst+1> queue_{}; // one empty slot distinguishes full from empty
};
} // namespace pikoo::camera
