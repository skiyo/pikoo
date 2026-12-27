// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <atomic>
#include <cerrno>

namespace pikoo::live_media {
// One instance per link. A receipt, peer callback or close during cleanup
// must not replace the original transport failure. Labels are static and
// never contain SDP, service responses, addresses or user input.
class LinkFault {
  std::atomic_flag claimed_ = ATOMIC_FLAG_INIT;
  std::atomic<const char *> label_{nullptr};
  int code_ = 0;
public:
  void record(const char *label, int code = 0) {
    if (claimed_.test_and_set()) return;
    code_ = code;
    label_.store(label, std::memory_order_release);
  }
  void read(int code, int fin) {
    record(code == fin ? "rtc_peer_eof" : "rtc_read", code);
  }
  void write(int code) {
    record(code == -ETIMEDOUT ? "rtc_write_timeout" :
           code == -ECANCELED ? "rtc_write_cancel" : "rtc_write", code);
  }
  const char *label() const { return label_.load(std::memory_order_acquire); }
  int code() const { return label() ? code_ : 0; }
};
} // namespace pikoo::live_media
