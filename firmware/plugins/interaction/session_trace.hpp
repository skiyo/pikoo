// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <array>
#include <cstdint>
#include <mutex>

namespace pikoo::diagnostic {
// USB compatibility field. Boot history has no authority to initiate Live.
inline constexpr bool boot_auto_allowed = false;
enum class Source { None, Power, Keyword, K1, USB, Photo, Button, Reading, K3 };
constexpr const char *name(Source source) {
  constexpr const char *names[] = {"none",   "power_on", "keyword",
                                   "K1",     "USB",      "photo_resume",
                                   "button", "file_read", "K3"};
  return names[unsigned(source)];
}

struct Wake {
  Source source = Source::None;
  uint32_t epoch = 0;
  uint64_t at = 0;
  float score = 0, rms = 0;
  uint32_t duration = 0;
  explicit operator bool() const { return source != Source::None; }
};

// Producers cannot re-tag a delayed inference with a newer audio generation.
class Inbox {
  std::mutex lock_;
  Wake next_;
public:
  bool pending() {
    std::lock_guard<std::mutex> guard(lock_);
    return bool(next_);
  }
  void reset() {
    std::lock_guard<std::mutex> guard(lock_);
    next_ = {};
  }
  void post(Wake w) {
    std::lock_guard<std::mutex> guard(lock_);
    if (!next_ || int32_t(w.epoch - next_.epoch) > 0 ||
        (w.epoch == next_.epoch && (w.source == Source::K3 ||
         (next_.source == Source::Keyword && w.source == Source::USB))))
      next_ = w;
  }
  Wake take(uint32_t epoch, uint64_t now, bool blocked) {
    std::lock_guard<std::mutex> guard(lock_);
    const Wake w = next_;
    next_ = {};
    return !blocked && epoch == w.epoch && now >= w.at && now - w.at <= 750
        ? w : Wake{};
  }
};

// Only static labels and numeric measurements may cross this boundary.
struct Summary {
  Wake wake;
  uint32_t session = 0;
  const char *phase = "boot", *reason = "none";
  int close = 0;
  bool requested = false, received = false, finished = true;
};
struct Entry {
  uint64_t at;
  uint32_t session;
  const char *event;
  int value;
};
class Trace {
  std::mutex mutex_;
  Summary data_;
  std::array<Entry, 64> ring_{};
  uint32_t count_ = 0;
  void add(uint64_t at, const char *event, int value = 0) {
    ring_[count_++ % ring_.size()] = {at, data_.session, event, value};
  }
public:
  void begin(Wake wake) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto id = data_.session + 1;
    data_ = {wake, id, "connecting"};
    data_.finished = false;
    add(wake.at, name(wake.source), int(wake.duration));
  }
  void note(uint64_t at, const char *event, int value = 0) {
    std::lock_guard<std::mutex> lock(mutex_);
    add(at, event, value);
  }
  void phase(uint64_t at, const char *phase) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (data_.finished) return;
    data_.phase = phase;
    add(at, phase);
  }
  void greeting(uint64_t at, bool audio) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (data_.finished) return;
    (audio ? data_.received : data_.requested) = true;
    add(at, audio ? "greeting_audio" : "greeting_requested");
  }
  void finish(uint64_t at, const char *why, int close = 0) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (data_.finished) return;
    data_.finished = true;
    data_.reason = why;
    data_.close = close;
    add(at, why, close);
  }
  Summary latest() {
    std::lock_guard<std::mutex> lock(mutex_);
    return data_;
  }
  template <typename Write> void dump(Write emit) {
    uint32_t end;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      end = count_;
    }
    for (auto i = end > ring_.size() ? end - ring_.size() : 0; i < end; ++i) {
      Entry item;
      {
        std::lock_guard<std::mutex> lock(mutex_);
        if (count_ - i > ring_.size()) continue;
        item = ring_[i % ring_.size()];
      }
      emit(item); // Never hold the lock during USB I/O.
    }
  }
};
} // namespace pikoo::diagnostic
