#pragma once
#include <cstdint>
namespace pikoo {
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
