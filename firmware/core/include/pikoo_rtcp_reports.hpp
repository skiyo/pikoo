// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstddef>
#include <cstdint>

namespace pikoo::live_media {
// Read only the reception blocks for this call's audio SSRC (RFC 3550
// section 6.4). No retained packets. Missing feedback is not zero loss.
class AudioReports {
 public:
  struct Sample {
    unsigned loss, fraction, behind, jitter;
  };

  void sent(const uint8_t *p,size_t bytes) {
    if (!p || bytes<12 || p[0]>>6!=2 || (p[1]&127)!=0) return;
    source_=word(p+8);
    sequence_=half(p+2);
    active_=true;
  }

  template<class Receive>
  void read(const uint8_t *p,size_t bytes,Receive receive) const {
    if (!active_ || !p) return;
    while (bytes>=4 && p[0]>>6==2) {
      const size_t length=4u*(1u+half(p+2));
      if (length>bytes) return;
      size_t end=length;
      if (p[0]&0x20) {
        const unsigned padding=p[length-1];
        if (length!=bytes || !padding || padding>length-4) return;
        end-=padding;
      }
      if (p[1]==200 || p[1]==201) {
        const unsigned offset=p[1]==200 ? 28 : 8;
        const unsigned count=p[0]&31;
        if (offset+24u*count>end) return;
        for (unsigned i=0;i<count;++i) {
          const auto *b=p+offset+i*24;
          if (word(b)!=source_) continue;
          // The cumulative field is signed. Duplicates may make it
          // negative. Sequence distance includes transit in both directions.
          const unsigned raw=word(b+4)&0xffffff;
          const unsigned delta=uint16_t(sequence_-half(b+10));
          receive(Sample{raw&0x800000 ? 0u : raw, b[4],
                         delta<0x8000 ? delta : 0u, word(b+12)});
        }
      }
      p+=length;
      bytes-=length;
    }
  }
 private:
  static uint16_t half(const uint8_t *p) { return uint16_t((p[0]<<8)|p[1]); }
  static uint32_t word(const uint8_t *p) { return (uint32_t(half(p))<<16)|half(p+2); }
  uint32_t source_=0;
  uint16_t sequence_=0;
  bool active_=false;
};
} // namespace pikoo::live_media
