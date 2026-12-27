// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace pikoo::live_media {
namespace rtcp {
inline uint16_t half(const uint8_t *p) { return uint16_t((p[0]<<8)|p[1]); }
inline uint32_t word(const uint8_t *p) { return (uint32_t(half(p))<<16)|half(p+2); }

// Only for authenticated RTCP. Validate compound packet lengths before
// visiting the report blocks (RFC 3550 6.4). Never retain packet data.
template<class Block, class Feedback>
void visit(const uint8_t *p,size_t bytes,uint32_t source,Block block,Feedback feedback) {
  if (!p) return;
  while (bytes>=4 && p[0]>>6==2) {
    const size_t length=4u*(1u+half(p+2));
    if (length>bytes) return;
    size_t end=length;
    if (p[0]&0x20) {
      const unsigned padding=p[length-1];
      if (length!=bytes || !padding || padding>length-4) return;
      end-=padding;
    }
    const unsigned count=p[0]&31;
    if (p[1]==200 || p[1]==201) {
      const unsigned offset=p[1]==200 ? 28 : 8;
      if (offset+24u*count>end) return;
      for (unsigned i=0;i<count;++i) {
        const auto *b=p+offset+i*24;
        if (word(b)!=source) continue;
        // Signed cumulative loss may be negative when packets are duplicated.
        const unsigned raw=word(b+4)&0xffffff;
        block(b,raw&0x800000 ? 0u : raw);
      }
    } else if ((p[1]==205 || p[1]==206) && end>=12 && word(p+8)==source) {
      feedback(p[1],count,end);
    }
    p+=length;
    bytes-=length;
  }
}
} // namespace rtcp

class AudioReports {
 public:
  struct Sample {
    unsigned loss, fraction, behind, jitter;
  };

  void sent(const uint8_t *p,size_t bytes) {
    if (!p || bytes<12 || p[0]>>6!=2 || (p[1]&127)!=0) return;
    source_=rtcp::word(p+8);
    sequence_=rtcp::half(p+2);
    active_=true;
  }

  template<class Receive>
  void read(const uint8_t *p,size_t bytes,Receive receive) const {
    if (!active_) return;
    rtcp::visit(p,bytes,source_,[&](const uint8_t *b,unsigned loss) {
      const unsigned delta=uint16_t(sequence_-rtcp::half(b+10));
      receive(Sample{loss,b[4],delta<0x8000 ? delta : 0u,rtcp::word(b+12)});
    },[](unsigned,unsigned,size_t){});
  }
 private:
  uint32_t source_=0;
  uint16_t sequence_=0;
  bool active_=false;
};

// One publisher per call. Diagnostics on another task may only read these
// scalars. A highest sequence is NOT a frame acknowledgement or decode count.
struct VideoMetrics {
  std::atomic<unsigned> packets{}, markers{}, multi{}, largest{}, over{}, repeated{}, gaps{};
  std::atomic<unsigned> reports{}, loss{}, peak_loss{}, fraction{}, through{}, covered{};
  std::atomic<unsigned> nack{}, pli{};
  void reset() {
    packets=markers=multi=largest=over=repeated=gaps=0;
    reports=loss=peak_loss=fraction=through=covered=nack=pli=0;
  }
};

// This offer contains PCMU (PT 0) and a single dynamic H.264 stream, no
// RTX or other dynamic payload types. Count only successful wire sends.
class VideoReports {
 public:
  static bool video(const uint8_t *p,size_t n) {
    return p && n>=12 && p[0]>>6==2 && (p[1]&127)>=96;
  }
  void sent(const uint8_t *p,size_t n,VideoMetrics &m) {
    if (!video(p,n)) return;
    const auto source=rtcp::word(p+8), stamp=rtcp::word(p+4);
    const uint16_t seq=rtcp::half(p+2);
    if (!span_ || source!=source_) {
      if (span_) { m.reset(); *this={}; }
      source_=source;
      first_=seq;
      last_=uint16_t(seq-1);
    }
    const unsigned step=uint16_t(seq-last_);
    if (!step || step>=0x8000) { ++m.repeated; return; }
    if (step>1) m.gaps+=step-1;
    span_+=step;
    last_=seq;
    ++m.packets;
    if (n>m.largest) m.largest=unsigned(n);
    if (n>1300) ++m.over;
    if (stamp!=stamp_) { stamp_=stamp; parts_=0; }
    ++parts_;
    if (p[1]&0x80) {
      if (parts_>1) ++m.multi;
      ends_[frames_%History]=span_;
      m.markers=++frames_;
      parts_=0;
    }
  }
  void read(const uint8_t *p,size_t bytes,VideoMetrics &m) const {
    if (!span_) return;
    rtcp::visit(p,bytes,source_,[&](const uint8_t *b,unsigned lost) {
      // Use the full extended highest sequence. A delayed report for a
      // previous 16-bit cycle must not advance this call's coverage.
      const uint32_t through=rtcp::word(b+8)-first_+1;
      if (!through || through>span_) return;
      if (through<m.through) return;
      m.through=through;
      m.loss=lost;
      if (lost>m.peak_loss) m.peak_loss=lost;
      if (b[4]>m.fraction) m.fraction=b[4];
      for (unsigned i=0;i<frames_ && i<History;++i) {
        if (ends_[(frames_-1-i)%History]<=through) { m.covered=frames_-i; break; }
      }
      ++m.reports;
    },[&](unsigned type,unsigned fmt,size_t end) {
      if (type==205 && fmt==1 && end>=16) ++m.nack;
      if (type==206 && fmt==1 && end==12) ++m.pli;
    });
  }
 private:
  static constexpr unsigned History=32;
  uint32_t source_=0, stamp_=0;
  uint16_t first_=0, last_=0;
  unsigned span_=0, parts_=0, frames_=0, ends_[History]{};
};
} // namespace pikoo::live_media
