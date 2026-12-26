// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace pikoo::live_media {

namespace duplex {

// The round-board full-duplex AFE returns the signal of the preceding 512-sample
// feed. The capture task may already have fed several more blocks by then.
// Carry only timing and reference metadata. A missing or stale entry falls
// back to the normal echo path, without waiting for the other core.
class EchoFrames {
 public:
  struct Context {
    float reference;
    bool separated;
  };

  // Capture task, before the real AFE feed.
  void publish(uint32_t stream, unsigned n, Context value) {
    if (writer_.next(stream, n)) {
      const auto pos = writer_.count++;
      const auto level = uint32_t(std::clamp(value.reference, 0.f, 32768.f) + .5f);
      entries_[pos % Slots] = tag(stream, pos) | (uint32_t(value.separated) << 16) | level;
    }
  }

  // Processing task, after discarding the primer. Neither a split fetch
  // nor an overrun can resume a misaligned timeline within this generation.
  Context fetch(uint32_t stream, unsigned n, Context fallback) {
    if (!reader_.next(stream, n)) return fallback;
    const auto pos = reader_.count++;
    if (!pos) return fallback;
    const uint64_t record = entries_[(pos-1) % Slots].load();
    if ((record >> 17) != (tag(stream, pos-1) >> 17)) {
      reader_.aligned = false;
      return fallback;
    }
    return {float(record & 0xffff), bool(record & 0x10000)};
  }

 private:
  struct Cursor {
    uint32_t stream = 0, count = 0;
    bool aligned = false;
    bool next(uint32_t epoch, unsigned samples) {
      if (epoch != stream) *this = {epoch, 0, true};
      if (samples != 512) aligned = false;
      return epoch && aligned;
    }
  } writer_, reader_;
  static constexpr unsigned Slots = 8;
  static uint64_t tag(uint32_t stream, uint32_t pos) {
    return (uint64_t(stream) << 32) | ((pos & 0x7fff) << 17);
  }
  std::atomic<uint64_t> entries_[Slots]{};
};

// Preserve peaks through the 16-bit full-duplex front end. Its nonlinear
// processing can distort loud vowels well before an ADC sample hits 32767.
// Reduce only hot blocks, before feeding the AFE. Scale MIC and reference
// together so the echo path still sees their original level ratio.
inline void reserve_headroom(int16_t *mr, unsigned frames) {
  constexpr int limit=13300;
  int peak=0;
  for (unsigned i=0; i<frames; ++i)
    peak=std::max(peak,std::abs(int(mr[2*i])));
  if (peak<=limit) return;
  const float scale=float(limit)/peak;
  for (unsigned i=0; i<2*frames; ++i)
    mr[i]=int16_t(scale*mr[i]);
}

struct Biquad {
  float b, a1, a2;
  float u = 0, v = 0;
  template<int Sign>
  float step(float x) {
    const float input = b*x;
    const float y = input + u;
    u = Sign*2*input - a1*y + v;
    v = input - a2*y;
    return y;
  }
};
inline int16_t sample(float x) {
  return int16_t(std::clamp(x, -32000.f, 32000.f));
}

// Sixth-order Butterworth high-pass at 5700 Hz on a 16 kHz mic.
// Preserve the upper consonant band when the speaker is quiet.
struct UpperBand {
  Biquad a{0.108300685f, 0.704092765f, 0.137295504f};
  Biquad b{0.122453975f, 0.796107226f, 0.285923125f};
  Biquad c{0.158281519f, 1.029032018f, 0.662158093f};
  float step(float x) { return c.step<-1>(b.step<-1>(a.step<-1>(x))); }
};

// In a quiet speaker gap some Mandarin fricatives have almost all
// their energy above the codec cutoff. Fold a bounded portion into
// the speech band only on blocks dominated by that actual consonant.
// Leave vowels, rumble, quiet rooms and ordinary mixed blocks alone.
inline void keep_consonants(int16_t *mr, unsigned n, int16_t *scratch,
                            float mic, float reference) {
  if (n < 32 || n > 512 || reference > 7 || mic <= 10) return;
  float flux = 0;
  for (unsigned i=1; i<n; ++i) {
    const float d = int(mr[2*i]) - int(mr[2*i-2]);
    flux += d*d;
  }
  if (flux < 1.28f*mic*mic*n) return;
  UpperBand filter;
  float power=0;
  for (unsigned i=0; i<n; ++i) {
    const float z = filter.step(mr[2*i]);
    if (i>=16) power += z*z;
    scratch[i]=sample(z);
  }
  const float level=std::sqrt(power/n);
  if (level < std::max(10.f, .3f*mic)) return;
  // Limit a short /s/ relative to its vowel after AFE gain and PCMU encoding.
  const float gain=std::min(1.85f, 50.f/(level+1));
  for (unsigned i=16; i<n; i+=2) {
    const auto value = (i&2) ? -int(scratch[i]) : int(scratch[i]);
    mr[2*i]=sample(mr[2*i]+gain*value);
  }
}

// Smooth gain on near speech before 8 kHz decimation. Never use boosted
// energy to decide whether someone spoke. Bound the gain on room noise and
// on ordinary far-end playback, including the AFE's delayed tail.
class SpeechLevel {
 public:
  bool apply(uint32_t stream, const int16_t *src, int16_t *dst, unsigned n,
             bool voiced, float reference, bool separated, bool opening = false) {
    if (stream != stream_) {
      *this = {};
      stream_ = stream;
    }
    if (!n) return false;
    // Keep the same uplink response through the last 128 ms of speaker
    // echo. Otherwise separation can expire in the middle of an
    // overlapping syllable, dropping both the EQ and the gain to unity.
    // A new, normal far-end block immediately restores echo protection.
    // A small first speaker block can still dominate MIC1. Do not let
    // the previous near-voice gain amplify that echo before AEC converges.
    const bool speaker = reference > 6.55f;
    if (speaker) {
      far_ = 16*128;
      separated_tail_ = separated;
    }
    if (far_ && separated_tail_) separated = true;
    const bool far = far_ > 0;
    far_ = far_ > n ? far_ - n : 0;
    float sum = 0, shaped = 0, peak = 0, changes = 0;
    for (unsigned i = 0; i < n; ++i) {
      const float x = src[i];
      const float previous = y_;
      y_ = .978f*(y_ + x - x_);
      x_ = x;
      sum += y_*y_;
      changes += (y_-previous)*(y_-previous);
      // 16 kHz peaking EQ, 340 Hz, Q=.86, +5 dB. Preserve the first
      // formant of a soft vowel without raising the overall target level.
      // VAD and the room-noise floor still see the unboosted signal.
      const float body = 1.04269265f*y_ + u_;
      u_ = 1.87346560f*(body-y_) + v_;
      v_ = .84759700f*y_ - .89028965f*body;
      const float z = (far && !separated) ? y_ : body;
      peak = std::max(peak, std::abs(z));
      shaped += z*z;
      dst[i] = sample(z);
    }
    const float rms = std::sqrt(sum/n);
    if (!far && !voiced && rms > 3 && rms < 2*noise_)
      noise_ += .05f*(rms-noise_);
    // The AFE can hold its speech flag across a quiet rustle. In the
    // opening only, require more than a weak high-frequency transient to
    // retire a queued greeting. Preserve consonants in the outgoing stream
    // at moderate gain, with no gate or additional delay on a soft vowel.
    const bool uncertain = opening && !far && rms < 256.f && changes > .35f*sum;
    const bool near = voiced && !uncertain && (far ? rms > std::max(440.f, 6*reference) :
        rms > std::max(55.f, 2*noise_));
    if (!far || separated) envelope_ = std::max(std::sqrt(shaped/n), envelope_*.961f);
    // Let a hot vowel settle towards the same level as a soft one instead
    // of forcing unity gain after applying the low-frequency boost.
    float target = std::clamp(4500.f/(envelope_+4), .45f, 32.f);
    if (far && !separated) continuation_ = 0;
    else if (!uncertain && rms >= 94 && changes < .4f*sum)
      continuation_ = 16*140;
    else continuation_ = continuation_ > n ? continuation_-n : 0;
    const bool echo = speaker && !separated && !near;
    if (far && !separated) target = echo ? .18f : 1.f;
    else if (rms < std::max(55.f, noise_*1.7f) && !near)
      target = continuation_ && rms > 24 ? std::clamp(gain_, 1.f, 12.f) : 1.f;
    else if (uncertain || (separated && rms < 260 && changes > .4f*sum))
      target = std::min(target, 4.f);
    // A loud consonant may immediately follow a weak vowel. Limiting only
    // the final gain would still clip the first 5 ms of the transition.
    const float ceiling = peak > 0 ? 27300.f/peak : 32.f;
    const float start = std::min(echo ? std::min(gain_, target) : gain_, ceiling);
    target = std::min(target, ceiling);
    for (unsigned i = 0; i < n; ++i) {
      const float multiplier = i < 80 ? start + (target-start)*i/80 : target;
      dst[i] = sample(dst[i]*multiplier);
    }
    gain_ = target;
    return near;
  }
 private:
  uint32_t stream_ = 0;
  unsigned continuation_ = 0;
  unsigned far_ = 0;
  bool separated_tail_ = false;
  float u_ = 0, v_ = 0;
  float x_ = 0, y_ = 0, gain_ = 1, envelope_ = 0, noise_ = 43;
};
} // namespace duplex
} // namespace pikoo::live_media
