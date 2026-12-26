// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstdint>
#include <cstring>

namespace pikoo::live_media {
// ESP-SR's buffer reset does not necessarily flush the overlap inside the
// echo canceller. Feed synthetic zeroes ahead of the first *real* frame and
// quarantine only that many output samples, independent of fetch boundaries.
struct FrontEndPrimer {
  static constexpr unsigned Blocks = 4;
  unsigned remaining = 0;
  void arm(unsigned feed_samples) { remaining=Blocks*feed_samples; }
  unsigned skip(unsigned samples) {
    const unsigned n=samples<remaining ? samples : remaining;
    remaining-=n;
    return n;
  }
};

// The 32 ms AFE fetch and 40 ms network tick periodically straddle each
// other. Give the first complete upload up to one tick of headroom. Never
// pause again during the same capture generation, even after starvation.
class CaptureCadence {
 public:
  // A busy core can delay a 32 ms fetch beyond the usual 8 ms phase step.
  // Allow three phase steps for a late fetch. Leave 16 ms for delivery
  // and keep servicing the peer. Never hold buffered audio or move the
  // next 40 ms deadline.
  static constexpr unsigned GraceMs = 24;
  bool retry(uint32_t epoch, unsigned queued, bool buffered, uint32_t late_ms) const {
    return epoch && epoch==stream_ && primed_ && !queued && !buffered &&
           late_ms<GraceMs;
  }
  bool read(uint32_t epoch, unsigned queued) {
    if (epoch!=stream_) {
      stream_=epoch;
      primed_=false;
    }
    if (!epoch || !queued) return false;
    const bool ready=primed_ || queued>=2;
    primed_=true;
    return ready;
  }
  bool started() const { return primed_; }
 private:
  uint32_t stream_=0;
  bool primed_=false;
};

// The RTC sender exclusively owns this ring. Incoming audio and input
// detection are observations, never producers. One put per 40 ms media tick,
// at most one output, no waiting, allocation, replay or RTP timestamp change.
class OpeningAudio {
 public:
  static constexpr unsigned Samples = 640, PeriodMs = 40;
  // Preserve initial consonants while the AFE resolves double-talk and
  // user onset. Reuse existing slots and retain the same hard time bound.
  static constexpr unsigned Lead = 9, Capacity = 76;
  // A Live hello has no separate end-of-playback marker. Anchor the
  // overlap window to its actual first audible PCM, not the request time.
  static constexpr unsigned ReplyMs = 1600, TimeoutMs = 3200;

  void clear() {
    head_=count_=quiet_=0;
    stream_=0;
    waiting_=false;
    held_=false;
  }
  void start(uint32_t epoch, uint64_t now) {
    clear();
    stream_=epoch;
    until_=now+TimeoutMs;
    waiting_=epoch!=0;
  }
  unsigned pending() const { return count_; }
  bool waiting() const { return waiting_; }

  // Keep a short lead-in before the AFE can report a voice onset. A brief
  // utterance arriving under the server's hello then stays in sequence
  // until the reply has passed, subject to an independent hard limit.
  bool next(uint32_t epoch, uint64_t now, uint64_t reply, bool onset, bool speech,
            const int16_t *in, int16_t *out) {
    if (stream_ && epoch!=stream_) clear();
    if (!epoch) return false;
    if (!waiting_ && !count_) {
      if (!in) return false;
      std::memcpy(out,in,Bytes);
      return true;
    }
    if (waiting_) {
      // Receiving the first hello just before the no-response deadline
      // must not erase the overlap window. The ring still bounds latency.
      const auto release=reply && reply<=until_ ? reply+ReplyMs : until_;
      if (now>=release) waiting_=false;
    }
    if (waiting_ && onset) held_=true;
    if (in) {
      auto &slot=ring_[(head_+count_)%Capacity];
      std::memcpy(slot.pcm,in,Bytes);
      slot.quiet=!speech && quiet(in);
      ++count_;
      // Even a silent or missing remote hello cannot overrun the ring.
      if (count_==Capacity) waiting_=false;
    }
    if (!count_ || (waiting_ && (held_ || count_<=Lead))) return false;
    // Recover the live offset only inside a sustained pause. Keep both
    // edges, and never skip a voiced block, even on continuous speech.
    if (!waiting_ && count_>1 && quiet_>=5 && front().quiet &&
        ring_[(head_+1)%Capacity].quiet)
      pop();
    std::memcpy(out,front().pcm,Bytes);
    quiet_=front().quiet ? quiet_+1 : 0;
    pop();
    return true;
  }

 private:
  static constexpr unsigned Bytes=Samples*sizeof(int16_t);
  struct Block { int16_t pcm[Samples]; bool quiet; };
  Block ring_[Capacity];
  unsigned head_=0, count_=0, quiet_=0;
  uint32_t stream_=0;
  uint64_t until_=0;
  bool waiting_=false, held_=false;
  Block &front() { return ring_[head_]; }
  void pop() { head_=(head_+1)%Capacity; --count_; }
  static bool quiet(const int16_t *pcm) {
    unsigned energy=0;
    for (unsigned i=0;i<Samples;++i) {
      const int v=pcm[i];
      if (v>240 || v< -240) return false;
      energy+=v*v;
    }
    return energy<=Samples*48*48;
  }
};
} // namespace pikoo::live_media
