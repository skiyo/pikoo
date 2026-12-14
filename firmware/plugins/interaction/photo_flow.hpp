// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstdint>

namespace pikoo::camera_companion {
enum class PhotoStage { Idle, Preview, Capture, Review, Sending, Answer };
enum class PhotoAction {
  None,
  Hint,
  Open,
  Shutter,
  Retake,
  Send,
  Cancel,
  Save
};

// A display write on a one-way SPI bus alone is insufficient. The
// 30499 module has a companion I2C controller on the same assembly.
constexpr bool review_evidence(bool acknowledged, bool transferred, bool lit,
                               uint32_t rendered, uint32_t requested) {
  return acknowledged && transferred && lit && requested && rendered == requested;
}

constexpr bool confirmation_ready(uint64_t shown, uint64_t now) {
  return shown && now >= shown && now - shown >= 600;
}

// Classify against the screen at key DOWN. Revalidate its revision on
// release and again on the session task before performing the action.
constexpr PhotoAction camera_action(PhotoStage stage, bool hold, bool ready) {
  switch (stage) {
  case PhotoStage::Idle: return hold ? PhotoAction::Open : PhotoAction::Hint;
  case PhotoStage::Preview:
    return hold ? PhotoAction::Cancel : ready ? PhotoAction::Shutter : PhotoAction::None;
  case PhotoStage::Review:
    return hold ? PhotoAction::Retake : ready ? PhotoAction::Send : PhotoAction::None;
  case PhotoStage::Sending: return PhotoAction::Cancel;
  case PhotoStage::Answer: return hold ? PhotoAction::Cancel : PhotoAction::Open;
  case PhotoStage::Capture: return PhotoAction::None;
  }
  return PhotoAction::None;
}

// Owned by the session task. Controls address a displayed photo, and each
// confirmation produces a fresh request ID even when retrying the same photo.
class PhotoFlow {
public:
  PhotoStage stage() const { return stage_; }
  uint32_t photo() const { return photo_; }
  uint32_t request() const { return request_; }
  bool expired(uint64_t at) const { return deadline_ && at >= deadline_; }

  void preview(uint64_t at) {
    clear();
    stage_ = PhotoStage::Preview;
    deadline_ = at + 30000;
  }
  uint64_t deadline() const { return deadline_; }
  bool capture(uint32_t displayed, uint64_t at) {
    if (stage_ != PhotoStage::Preview || displayed || expired(at))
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

  bool send(uint32_t displayed, uint64_t shown, uint64_t at) {
    if (stage_ != PhotoStage::Review || !matches(displayed) || expired(at) ||
        !confirmation_ready(shown, at))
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
