// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_pcmu.hpp"
#include <cstring>

namespace pikoo::live_media {

// Retain G.711 until playout. For the same 48 packets this bounds the payload
// at 45 KiB instead of 180 KiB of decoded PCM, with no per-packet allocations.
// Callers serialize push/take/reset. The consumer owns the decoder and output.
struct PcmuPacket {
  static constexpr unsigned MaxSamples=1920;
  uint8_t data[MaxSamples/2]{};
  unsigned bytes=0, rate=0;
  uint32_t opening=0;
  static bool valid(const uint8_t *data,size_t n,unsigned rate) {
    return data && n && (rate==16000 || rate==24000) && n<=MaxSamples/(rate/8000);
  }
  static bool voiced(const uint8_t *data,size_t n) {
    for (size_t i=0;i<n;++i) {
      const auto sample=Pcmu::decode(data[i]);
      if (sample>100 || sample< -100) return true;
    }
    return false;
  }
  unsigned unpack(Pcmu &decoder,int16_t (&out)[MaxSamples]) const {
    if (!valid(data,bytes,rate)) return 0;
    return unsigned(decoder.unpack(data,bytes,out,MaxSamples,rate));
  }
};

template<unsigned Capacity=48>
class PcmuInbox {
 public:
  static_assert(Capacity>0);
  bool push(const uint8_t *data,size_t n,unsigned rate,uint32_t opening) {
    if (count_==Capacity || !PcmuPacket::valid(data,n,rate)) return false;
    auto &dst=slots_[(head_+count_)%Capacity];
    std::memcpy(dst.data,data,n);
    dst.bytes=unsigned(n);
    dst.rate=rate;
    dst.opening=opening;
    ++count_;
    return true;
  }
  bool take(PcmuPacket &dst) {
    if (!count_) return false;
    auto &src=slots_[head_];
    std::memcpy(dst.data,src.data,src.bytes);
    dst.bytes=src.bytes;
    dst.rate=src.rate;
    dst.opening=src.opening;
    std::memset(src.data,0,src.bytes);
    head_=(head_+1)%Capacity;
    --count_;
    return true;
  }
  void clear() {
    while (count_) {
      auto &slot=slots_[(head_+--count_)%Capacity];
      std::memset(slot.data,0,slot.bytes);
    }
    head_=0;
  }
  unsigned size() const { return count_; }
 private:
  PcmuPacket slots_[Capacity]{};
  unsigned head_=0,count_=0;
};
static_assert(sizeof(PcmuInbox<>)<46*1024);
} // namespace pikoo::live_media
