// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstdint>
#include <cstddef>

namespace pikoo::live_media {
// esp_peer 1.5.8 with ICE TCP can deliver ordered DATA without returning
// SACKs. Track only this application's single reliable ordered channel.
// RFC 9260 section 3.3.4. A sender can wait for SACK after just one
// fragment. Confirm contiguous chunks independently of application events.
// Never acknowledge a gap. No payload is retained. Native SACKs take precedence.
class SctpReceipts {
 public:
  using Byte=uint8_t;
  static constexpr size_t size=28;
  static uint32_t get(const Byte *p) {
    return (uint32_t(p[0])<<24)|(p[1]<<16)|(p[2]<<8)|p[3];
  }
  static void put(Byte *p,uint32_t v) {
    for (int i=3;i>=0;--i) { p[i]=Byte(v); v>>=8; }
  }
  static uint32_t checksum(const Byte *p,size_t n) {
    uint32_t c=0xffffffff;
    for (size_t i=0;i<n;++i) {
      if (i<8 || i>=12) c^=p[i];
      for (int j=0;j<8;++j) c=(c>>1)^((c&1)?0x82f63b78u:0u);
    }
    return __builtin_bswap32(~c);
  }
  void sent(const Byte *p,size_t n) {
    if (!p || n<16) return;
    if (p[12]==1 && n>=32 && !paired_) {
      ports_=get(p);
      local_=get(p+16);
    } else if (get(p)==ports_ && p[12]==10 && get(p+4)==remote_) {
      paired_=true;
    } else if (paired_ && n>=28 && p[12]==3 && get(p+4)==remote_) {
      native_=true;
    }
  }
  void received(const Byte *p,size_t n) {
    if (!p || !local_ || n<16 || get(p+4)!=local_ ||
        get(p)!=((ports_<<16)|(ports_>>16)) || native_) return;
    if (get(p+8)!=checksum(p,n)) { ++invalid; return; }
    if (!paired_ && p[12]==2 && n>=32) {
      remote_=get(p+16);
      next_=get(p+28);
      return;
    }
    if (!paired_ || !remote_) return;
    size_t i=12;
    while (n-i>=4) {
      const auto *c=p+i;
      const unsigned len=c[2]*256+c[3];
      const unsigned padded=(len+3)&~3u;
      if (len<4 || padded>n-i) return;
      i+=padded;
      if (*c!=0) continue;
      if (len<16 || (c[1]&4)) return;
      const auto tsn=get(c+4);
      if (tsn!=next_) {
        if (delivered_ && int32_t(tsn-accepted_)<=0) pending_=true;
        continue;
      }
      if (tail_-head_>=capacity) return;
      const auto protocol=get(c+12);
      if (protocol!=50 && protocol!=51) return; // DCEP or UTF-8
      // One datagram can carry several ordered messages. Match the
      // callback for each complete message, in order, before advancing.
      if (c[1]&2) {
        if (fragment_) return;
        message_=get(c+8);
        protocol_=protocol;
        bytes_=0;
        fragment_=true;
      }
      if (!fragment_ || get(c+8)!=message_ || protocol!=protocol_) return;
      if (len<=16 || len-16>65536-bytes_) return;
      bytes_+=len-16;
      ++next_;
      ++data;
      if (c[1]&1) {
        queue_[tail_++%capacity]={tsn,uint16_t(message_>>16),protocol==51};
        fragment_=false;
      }
    }
  }
  void delivered(unsigned stream,bool text) {
    if (native_ || head_==tail_) return;
    const auto &item=queue_[head_%capacity];
    if (item.stream!=stream || item.text!=text) return;
    ++head_;
    accepted_=item.tsn;
    delivered_=pending_=true;
  }
  bool ack(Byte (&p)[size]) {
    if (native_) return false;
    // Invoked after the peer pump has consumed this DATA and only while
    // healthy. Unblock the sender's congestion window on partial DATA.
    // Leave the final fragment pending until the ordered message callback.
    if (fragment_ && head_==tail_ && (!delivered_ || accepted_!=next_-1)) {
      accepted_=next_-1;
      delivered_=pending_=true;
    }
    if (!delivered_ || !pending_) return false;
    pending_=false;
    put(p,ports_);
    put(p+4,remote_);
    put(p+12,0x03000010);
    put(p+16,accepted_);
    put(p+20,65536);
    put(p+24,0);
    put(p+8,checksum(p,size));
    ++sent_count;
    return true;
  }
  unsigned data=0,invalid=0,sent_count=0;
 private:
  uint32_t ports_=0, local_=0, remote_=0, next_=0, accepted_=0;
  static constexpr unsigned capacity=64;
  struct Message { uint32_t tsn; uint16_t stream; bool text; };
  Message queue_[capacity]{};
  unsigned head_=0,tail_=0;
  uint32_t message_=0,protocol_=0,bytes_=0;
  bool native_=false, paired_=false, fragment_=false;
  bool delivered_=false,pending_=false;
};
} // namespace pikoo::live_media
