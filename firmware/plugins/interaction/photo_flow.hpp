// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstdint>

namespace pikoo::camera_companion {
enum class PhotoStage { Idle, Capture, Review, Sending, Answer };
enum class PhotoAction { Shutter, Retake, Send, Cancel };

// Owned by the session task. Controls address a displayed photo, and each
// confirmation produces a fresh request ID even when retrying the same photo.
class PhotoFlow {
public:
  PhotoStage stage() const { return stage_; }
  uint32_t photo() const { return photo_; }
  uint32_t request() const { return request_; }
  bool expired(uint64_t at) const { return deadline_ && at >= deadline_; }

  bool capture(uint32_t displayed, uint64_t at) {
    if (!((stage_ == PhotoStage::Idle && !displayed) ||
          (stage_ == PhotoStage::Review && matches(displayed))))
      return false;
    photo_ = next();
    stage_ = PhotoStage::Capture;
    deadline_ = at + 18000;
    return true;
  }

  bool review(uint32_t id, uint64_t at) {
    if (stage_ != PhotoStage::Capture || !matches(id))
      return false;
    review_for(at);
    return true;
  }

  bool send(uint32_t displayed, uint64_t at) {
    if (stage_ != PhotoStage::Review || !matches(displayed) || expired(at))
      return false;
    request_ = next();
    stage_ = PhotoStage::Sending;
    deadline_ = at + 25000;
    return true;
  }

  bool complete(uint32_t id, bool success, uint64_t at) {
    if (stage_ != PhotoStage::Sending || !id || id != request_)
      return false;
    if (success && !expired(at)) {
      stage_ = PhotoStage::Answer;
      deadline_ = 0;
      request_ = 0;
    } else
      review_for(at);
    return true;
  }

  bool matches(uint32_t id) const { return id && photo_ == id; }

  void clear() {
    stage_ = PhotoStage::Idle;
    photo_ = request_ = 0;
    deadline_ = 0;
  }

private:
  uint32_t next() {
    if (++sequence_ == 0)
      ++sequence_;
    return sequence_;
  }

  void review_for(uint64_t at) {
    stage_ = PhotoStage::Review;
    request_ = 0;
    deadline_ = at + 30000;
  }

  PhotoStage stage_ = PhotoStage::Idle;
  uint32_t photo_ = 0, request_ = 0, sequence_ = 0;
  uint64_t deadline_ = 0;
};
} // namespace pikoo::camera_companion
