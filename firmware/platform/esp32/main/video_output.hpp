// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace pikoo::live_media {
// Binding belongs to the sending Endpoint, which outlives esp_peer_close.
// esp_peer 1.5.8 reserves space *after* the fixed RTP header and before
// the H.264 NAL/FU-A. Its unadjusted 1300 byte packets exceed the peer's
// 1300 byte datagram reader once transport overhead is added. Reserve 128
// bytes at packetization, then exclude that unused gap before delivery.
// The SDK still owns FU-A boundaries, timestamps, sequence and marker bits.
struct VideoOutput {
  using Packet = void (*)(uint8_t *, size_t, void *);
  static constexpr size_t Header = 12, Limit = 1300;
  static constexpr uint8_t Reserve = 128;
  static_assert(Reserve >= Header && Reserve%4 == 0);
  void *peer = nullptr, *encoder = nullptr, *context = nullptr;
  Packet deliver = nullptr;
  unsigned packets = 0, fragments = 0, markers = 0;
  bool invalid = false, online = false;

  static void forward(uint8_t *data, size_t bytes, void *opaque) {
    auto &out = *static_cast<VideoOutput *>(opaque);
    // No CSRC, padding, header extensions or TWCC in this profile.
    if (out.invalid || !out.deliver || !data || bytes <= Header+Reserve || bytes > Limit ||
        data[0] != 0x80 || (data[1]&127) < 96) {
      out.invalid = true;
      return;
    }
    // The payload and encoder's reusable header stay in place. Only copy
    // the twelve header bytes into the gap, with the same alignment.
    auto *p = data+Reserve;
    std::memcpy(p,data,Header);
    const unsigned type=p[Header]&31;
    if (!type || (type>23 && type!=28) || (type==28 && bytes<=Header+Reserve+2)) {
      out.invalid=true;
      return;
    }
    ++out.packets;
    if (p[1]&0x80) ++out.markers;
    if (type==28) ++out.fragments;
    out.deliver(p,bytes-Reserve,out.context);
  }
};
} // namespace pikoo::live_media
