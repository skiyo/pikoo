// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstddef>

namespace pikoo::live_media {
// G.711 µ-law, static RTP payload type 0. All resampling state is per call.
class Pcmu {
 public:
  // Keep the capture/AFE queue at 40 ms. The receiver consumes 20 ms
  // speech packets, including during silence, from the first RTP tick.
  static constexpr int packet_ms=20, packet_bytes=8*packet_ms;
  template<typename Send>
  static bool send_pair(uint32_t &next_ms,uint8_t *data,int size,Send send) {
    if (!data || size!=2*packet_bytes) return false;
    for (int offset=0; offset<size; offset+=packet_bytes) {
      if (!send(next_ms,data+offset,packet_bytes)) return false;
      // The peer has already allocated this RTP sequence number. Even if
      // cancellation discards the held packet before the proxy write, the
      // next silence packet must not reuse its media timestamp.
      next_ms+=packet_ms;
    }
    return true;
  }
  static uint8_t encode(int16_t sample) {
    const int sign=sample<0 ? 0x80 : 0;
    int m=std::min(32635,sample<0 ? -int(sample) : int(sample))+132;
    int segment=0;
    while (m>255) { m>>=1; ++segment; }
    return uint8_t(~(sign | (segment<<4) | ((m>>3)&15)));
  }
  static int16_t decode(uint8_t code) {
    unsigned b=uint8_t(~code);
    const int v=int((132+8*(b&15))<<((b>>4)&7))-132;
    return int16_t(b&128 ? -v : v);
  }
  // 16 kHz mono from the echo canceller. Low-pass before decimation.
  // Symmetric 19-tap Hamming-windowed sinc at 3520 Hz, Q15, unity DC gain.
  bool pack(const int16_t *in,size_t n,uint8_t *dst,size_t bytes) {
    if (!in || !dst || !n || n%2 || n/2>bytes) return false;
    static constexpr int k[]={-12,-141,-70,489,565,-1109,-2265,1717,9984};
    for (size_t i=0;i<n;i+=2) {
      step(in[i]); step(in[i+1]);
      const auto *p=line_+pos_;
      int acc=14452*p[9];
      for (int j=0;j<9;++j) acc+=k[j]*(int(p[j])+p[18-j]);
      dst[i/2]=encode(int16_t(std::clamp(acc/32768,-32768,32767)));
    }
    return true;
  }
  size_t unpack(const uint8_t *pkt,size_t n,int16_t *out,size_t samples,unsigned rate) {
    if (!pkt || !out || (rate!=16000 && rate!=24000)) return 0;
    const int scale=rate/8000;
    if (!n || n>samples/scale) return 0;
    for (size_t i=0;i<n;++i) {
      int cur=decode(pkt[i]);
      for (int j=1;j<=scale;++j)
        *out++=int16_t(prev_+(cur-prev_)*j/scale);
      prev_=cur;
    }
    return n*scale;
  }
 private:
  void step(int16_t value) {
    line_[pos_]=line_[pos_+19]=value;
    if (++pos_==19) pos_=0;
  }
  int16_t line_[38]{};
  int pos_=0,prev_=0;
};
} // namespace pikoo::live_media
