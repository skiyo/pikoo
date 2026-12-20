// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstdint>
#include <cstring>

namespace pikoo::live_media {

// RFC 4571 stream deframing. A TLS read may return only a length byte, or
// finish a packet on a later poll. Never treat a partial packet as a new one.
class PacketReader {
 public:
  static constexpr int limit = 4096;
  template<typename Read>
  int next(uint8_t *out, int room, Read read) {
    if (failed_ || !out || room<=0) return -1;
    for (int n=0;n<4;n++) {
      if (used_-head_>=2) {
        auto start=bytes_+head_;
        const int length=(int(start[0])<<8)|start[1];
        if (length>limit || length>room) return fail();
        if (used_-head_>=length+2) {
          head_+=length+2;
          if (!length) continue;
          memcpy(out,start+2,length);
          return length;
        }
      }
      // Read a TLS record once, including coalesced packets. Retain a
      // partial header or payload across a nonblocking poll.
      if (head_) {
        used_-=head_;
        if (used_) memmove(bytes_,bytes_+head_,used_);
        head_=0;
      }
      const int missing=int(sizeof(bytes_))-used_;
      int got=read(bytes_+used_,missing);
      if (got==0) return 0;
      if (got<0 || got>missing) return fail();
      used_+=got;
    }
    return 0;
  }
 private:
  int fail() { failed_=true; return -1; }
  int head_=0,used_=0;
  uint8_t bytes_[limit+2];
  bool failed_=false;
};

} // namespace pikoo::live_media
