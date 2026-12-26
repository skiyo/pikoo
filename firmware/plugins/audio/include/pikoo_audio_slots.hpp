#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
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
// After RX enable the first word can contain a single full-scale impulse
// in either ADC slot, including the reference alone. Compare each channel
// against the next millisecond already in this block. A sustained onset
// survives, including a zero crossing at the second sample. No added wait.
inline void es7210_clean_start(int32_t *slots, size_t frames) {
  constexpr size_t lookahead = 16; // 16 kHz, two 32-bit slots per frame
  if (frames <= lookahead) return;
  int16_t m, r;
  es7210_mr(slots[0], m, r);
  int mic_max = 64, ref_max = 16;
  for (size_t i=1; i<=lookahead; ++i) {
    int16_t left, right;
    es7210_mr(slots[2*i], left, right);
    mic_max = std::max(mic_max, std::abs(int(left)));
    ref_max = std::max(ref_max, std::abs(int(right)));
  }
  uint32_t replace = 0;
  if (std::abs(int(m)) > 8*mic_max) replace |= 0xffff0000u;
  if (std::abs(int(r)) > 8*ref_max) replace |= 0x0000ffffu;
  slots[0] = int32_t((uint32_t(slots[0]) & ~replace) | (uint32_t(slots[2]) & replace));
}
// The ES8311 reads 16 significant bits from each 32-clock stereo slot.
inline int32_t dac_slot(int16_t sample){return int32_t(sample)*65536;}
}
