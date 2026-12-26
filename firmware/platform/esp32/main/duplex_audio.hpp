// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace pikoo::live_media {

// The enclosure couples the first syllable of the remote greeting straight
// back into MIC1 before the adaptive filter has converged. Reserve a low band
// for near speech only during that short, locally tagged speaker overlap.
// Each worker owns its filters. No audio crosses tasks via this marker.
class GreetingClock {
 public:
  void played(uint32_t call, uint32_t at) {
    last_ = (uint64_t(call) << 32) | at;
  }
  bool recent(uint32_t call, uint32_t at) const {
    const uint64_t last = last_.load();
    // Includes DAC buffering, acoustic decay and one 32 ms AFE frame.
    return call && uint32_t(last >> 32) == call && at - uint32_t(last) <= 160;
  }
 private:
  std::atomic<uint64_t> last_{};
};

namespace duplex {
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

// Fourth-order Butterworth sections. The greeting is shaped in-place on
// the playback worker only. Neither the user's volume nor replies change.
class Hello {
 public:
  void render(uint32_t call, unsigned rate, int16_t *pcm, unsigned n) {
    if (!call || (rate != 16000 && rate != 24000)) return;
    if (call != call_ || rate != rate_) {
      call_ = call;
      rate_ = rate;
      // High-pass at 1380 Hz, after the remote codec and before the DAC.
      if (rate == 16000) {
        a_ = {0.628746121f, -1.160451843f, 0.354532641f};
        b_ = {0.775323333f, -1.430983605f, 0.670309726f};
      } else {
        a_ = {0.729492863f, -1.410321836f, 0.507649618f};
        b_ = {0.852416515f, -1.647968998f, 0.761697060f};
      }
    }
    for (unsigned i = 0; i < n; ++i)
      pcm[i] = sample(0.4f*b_.step<-1>(a_.step<-1>(pcm[i])));
  }
 private:
  Biquad a_{}, b_{};
  uint32_t call_ = 0;
  unsigned rate_ = 0;
};

class NearVoice {
 public:
  // Work in the current MIC1 / MIC3 block. A silent amplifier, unavailable
  // reference or unrelated playback must leave the regular AEC path intact.
  bool separate(uint32_t call, int16_t *mr, unsigned n, int16_t *scratch,
                float mic, float reference) {
    if (!call || !n || n > 512 || reference <= 6.55f) return false;
    if (call_ != call) {
      call_ = call;
      x_ = y_ = 0;
    }
    for (unsigned i = 0; i < n; ++i) {
      const float x = mr[2*i];
      y_ = 0.973f*(y_ + x - x_);
      x_ = x;
      scratch[i] = sample(y_);
    }
    // 920 Hz at 16 kHz. Forward/backward across this one DMA block
    // preserves the timing of a vowel without a second frame of delay.
    for (int pass = 0; pass < 2; ++pass) {
      Biquad a{0.024331946f, -1.410321836f, 0.507649618f};
      Biquad b{0.028432015f, -1.647968998f, 0.761697060f};
      for (unsigned i = 0; i < n; ++i) {
        auto &v = scratch[pass ? n-i-1 : i];
        v = sample(b.step<1>(a.step<1>(v)));
      }
    }
    float sum = 0;
    for (unsigned i = 0; i < n; ++i) sum += float(scratch[i])*scratch[i];
    const float level = std::sqrt(sum/n);
    const float floor = 26.f + .08f*reference + .035f*mic;
    const float keep = std::clamp((level - .72f*floor)/50.f, .025f, 1.f);
    for (unsigned i = 0; i < n; ++i) {
      mr[2*i] = int16_t(keep*scratch[i]);
      // Do not subtract the broadband speaker twice from this narrow band.
      mr[2*i+1] = 0;
    }
    return level > floor+55;
  }
 private:
  uint32_t call_ = 0;
  float x_ = 0, y_ = 0;
};

// Smooth gain on near speech before 8 kHz decimation. Never use boosted
// energy to decide whether someone spoke. Bound the gain on room noise and
// on ordinary far-end playback, including the AFE's delayed tail.
class SpeechLevel {
 public:
  bool apply(uint32_t stream, const int16_t *src, int16_t *dst, unsigned n,
             bool voiced, float reference, bool hello, bool opening = false) {
    if (stream != stream_) {
      *this = {};
      stream_ = stream;
    }
    if (!n) return false;
    // Keep the same uplink response through the last 128 ms of greeting
    // echo. Otherwise the greeting clock can expire in the middle of an
    // overlapping syllable, dropping both the EQ and the gain to unity.
    // A new, normal far-end block immediately restores echo protection.
    if (reference > 18.f) {
      far_ = 16*128;
      from_hello_ = hello;
    }
    if (far_ && from_hello_) hello = true;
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
      const float z = (far && !hello) ? y_ : body;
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
    if (!far || hello) envelope_ = std::max(std::sqrt(shaped/n), envelope_*.961f);
    // Let a hot vowel settle towards the same level as a soft one instead
    // of forcing unity gain after applying the low-frequency boost.
    float target = std::clamp(4500.f/(envelope_+4), .45f, 32.f);
    if (far && !hello) target = 1.f;
    else if (rms < std::max(55.f, noise_*1.7f) && !near) target = 1.f;
    else if (uncertain) target = std::min(target, 4.f);
    // A loud consonant may immediately follow a weak vowel. Limiting only
    // the final gain would still clip the first 5 ms of the transition.
    const float ceiling = peak > 0 ? 27300.f/peak : 32.f;
    const float start = std::min(gain_, ceiling);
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
  unsigned far_ = 0;
  bool from_hello_ = false;
  float u_ = 0, v_ = 0;
  float x_ = 0, y_ = 0, gain_ = 1, envelope_ = 0, noise_ = 43;
};
} // namespace duplex
} // namespace pikoo::live_media
