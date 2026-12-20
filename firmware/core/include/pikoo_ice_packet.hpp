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
      const int missing=need_-used_;
      int got=read(bytes_+used_,missing);
      if (got==0) return 0;
      if (got<0 || got>missing) return fail();
      used_+=got;
      if (used_!=need_) continue;
      if (need_==2) {
        int length=(int(bytes_[0])<<8)|bytes_[1];
        if (!length) { used_=0; continue; }
        if (length>limit) return fail();
        need_+=length;
        continue;
      }
      int size=need_-2;
      if (size>room) return fail();
      memcpy(out,bytes_+2,size);
      used_=0;
      need_=2;
      return size;
    }
    return 0;
  }
 private:
  int fail() { failed_=true; return -1; }
  int used_=0,need_=2;
  uint8_t bytes_[limit+2];
  bool failed_=false;
};

} // namespace pikoo::live_media
