// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstdint>
#include <cerrno>
#include <cstring>

namespace pikoo::live_media {

// RFC 4571 stream deframing. A TLS read may return only a length byte, or
// finish a packet on a later poll. Never treat a partial packet as a new one.
class PacketReader {
 public:
  static constexpr int limit = 4096;
  // The peer can drain many coalesced packets in a single poll. During
  // full-duplex audio bound that work and leave the rest in order for the
  // next poll. Setup and shutdown use the original unbounded reader.
  // A burst of inbound frames can cost more than one 40 ms mic tick.
  // Near (or past) its deadline, yield after one packet. Retain any
  // coalesced bytes and keep servicing both directions even under load.
  void begin_slice(int32_t until_audio_ms = 40) {
    remaining_ = until_audio_ms <= 12 ? 1 : 3;
  }
  bool sliced() const { return remaining_ >= 0; }
  bool exhausted() const { return remaining_ == 0; }
  void end_slice() { remaining_ = -1; }
  template<typename Read>
  int next(uint8_t *out, int room, Read read) {
    if (failed_ || !out || room<=0) return -1;
    if (exhausted()) return 0;
    for (int n=0;n<4;n++) {
      if (used_-head_>=2) {
        auto start=bytes_+head_;
        const int length=(int(start[0])<<8)|start[1];
        if (length>limit || length>room) return fail();
        if (used_-head_>=length+2) {
          head_+=length+2;
          if (!length) continue;
          if (sliced()) --remaining_;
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
  int head_=0,used_=0,remaining_=-1;
  uint8_t bytes_[limit+2];
  bool failed_=false;
};

// Our nonblocking proxy transport reports zero on a readiness timeout.
// Keep the writer lock and the exact TLS input span across WANT_WRITE.
// Only positive progress may advance it. A short stall should reduce the
// video cadence, not discard a prefix or create a second copy of the RTP.
template<typename Clock, typename Allowed, typename Send>
int write_stream(uint8_t *data, int len, uint32_t start, Clock now,
                 Allowed allowed, Send send, unsigned &timeouts) {
  // The 80-slot mic ring has 3.2 s of capacity. Bound a single blocked
  // record to 15 slots, including partial progress. Keep short cancel polls.
  constexpr uint32_t budget = 600, slice = 25;
  int pos = 0;
  timeouts = 0;
  while (pos < len) {
    const uint32_t elapsed = now() - start;
    if (elapsed >= budget || timeouts >= budget/slice) return -ETIMEDOUT;
    if ((timeouts || pos) && !allowed()) return -ECANCELED;
    const uint32_t left = budget - elapsed;
    const int n = send(data+pos, len-pos, left < slice ? left : slice);
    if (n < 0) return n;
    if (n > len-pos) return -EIO;
    if (!n) ++timeouts;
    pos += n;
  }
  return pos;
}

// RFC 4571 framing happens after SRTP. Keep the peer's datagrams intact,
// but let two consecutive audio packets share one proxy write. A lone
// packet must be flushed or cancelled before leaving the same sender tick.
class PacketWriter {
 public:
  template<typename Write>
  bool frame(const uint8_t *data, int len, bool first_audio, Write write) {
    if (failed_ || !data || len<1 || len>PacketReader::limit) return fail();
    if (used_+len+2>int(sizeof(bytes_)) && !flush(write)) return false;
    const bool hold=first_audio && !used_ && len>=12 &&
                    (data[0]&0xc0)==0x80 && (data[1]&0x7f)==0;
    bytes_[used_++]=uint8_t(len>>8);
    bytes_[used_++]=uint8_t(len);
    std::memcpy(bytes_+used_,data,len);
    used_+=len;
    return hold || flush(write);
  }
  template<typename Write>
  bool flush(Write write) {
    if (failed_) return false;
    for (int pos=0;pos<used_;) {
      const int n=write(bytes_+pos,used_-pos);
      if (n<=0 || n>used_-pos) return fail();
      pos+=n;
    }
    used_=0;
    return true;
  }
  void discard() { used_=0; }
 private:
  bool fail() { failed_=true; discard(); return false; }
  uint8_t bytes_[PacketReader::limit+2];
  int used_=0;
  bool failed_=false;
};

} // namespace pikoo::live_media
