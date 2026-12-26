#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
namespace pikoo {
// An IDF read can abandon the remainder of its current descriptor when
// the RX queue fills, before the overflow callback fires. End every read
// on a DMA boundary. Keep the tail here, under the input task's ownership.
class MicrophoneBlocks {
 public:
  static constexpr size_t DmaFrames=160, MaxFrames=512;
  void reset() { tail_=offset_=0; }
  int32_t *data() { return slots_; }

  template<class Receive>
  bool read(size_t frames, Receive receive) {
    if (!frames || frames>MaxFrames) return false;
    if (tail_) std::memmove(slots_,slots_+2*offset_,2*tail_*sizeof(*slots_));
    if (tail_<frames) {
      const auto extra=((frames-tail_+DmaFrames-1)/DmaFrames)*DmaFrames;
      if (!receive(slots_+2*tail_,2*extra*sizeof(*slots_))) {
        reset();
        return false;
      }
      tail_+=extra;
    }
    offset_=frames;
    tail_-=frames;
    return true;
  }
 private:
  size_t offset_=0, tail_=0;
  int32_t slots_[2*(MaxFrames+DmaFrames)]{};
};

// ES7210 datasheet Fig. 2e: TDM I2S wire order is ADC1, ADC3,
// ADC2, ADC4. Reading two 32-bit I2S slots preserves each 16-bit pair.
inline void es7210_mr(int32_t left_slot,int16_t &mic,int16_t &reference) {
  mic=static_cast<int16_t>(uint32_t(left_slot)>>16);
  reference=static_cast<int16_t>(uint32_t(left_slot)&0xffffu);
}
// The first I2S word on RX enable can contain the same large edge in
// both slots. Never discard an entire DMA block (or an unmatched onset).
inline int32_t es7210_first_word(int32_t first, int32_t next) {
  int16_t m,r,n,q;
  es7210_mr(first,m,r);
  es7210_mr(next,n,q);
  return (m>8192 || m< -8192) && m==r && n>-1024 && n<1024 &&
         q>-1024 && q<1024 ? next : first;
}
// The ES8311 reads 16 significant bits from each 32-clock stereo slot.
inline int32_t dac_slot(int16_t sample){return int32_t(sample)*65536;}
}
