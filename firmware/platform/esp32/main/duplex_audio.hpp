// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace pikoo::live_media {

// Each worker owns its filters. Only a call id and a timestamp cross cores.
template<uint32_t Milliseconds>
class CallWindow {
 public:
  void mark(uint32_t call, uint32_t at) {
    last_ = (uint64_t(call) << 32) | at;
  }
  bool recent(uint32_t call, uint32_t at) const {
    const uint64_t last = last_.load();
    return call && uint32_t(last >> 32) == call && at - uint32_t(last) <= Milliseconds;
  }
 private:
  std::atomic<uint64_t> last_{};
};
// Include DAC buffering, acoustic decay and one 32 ms AFE frame.
using GreetingClock = CallWindow<160>;
using ReplyClock = CallWindow<224>;

namespace duplex {

// The K3 full-duplex AFE returns the signal of the preceding 512-sample
// feed. The capture task may already have fed several more blocks by then.
// Carry only timing and reference metadata. A missing or stale entry falls
// back to the normal echo path, without waiting for the other core.
class EchoFrames {
 public:
  struct Context {
    float reference;
    bool separated;
  };

  // Capture task, after any overlap decision, before the real AFE feed.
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
// Use the same response to detect and preserve the upper consonant band.
struct UpperBand {
  Biquad a{0.108300685f, 0.704092765f, 0.137295504f};
  Biquad b{0.122453975f, 0.796107226f, 0.285923125f};
  Biquad c{0.158281519f, 1.029032018f, 0.662158093f};
  float step(float x) { return c.step<-1>(b.step<-1>(a.step<-1>(x))); }
};

// An elliptic section has finite-frequency zeros, so its middle
// coefficient is independent of the two equal outer coefficients.
struct Section {
  float b, middle, a1, a2;
  float u = 0, v = 0;
  float step(float x) {
    const float input = b*x;
    const float y = input + u;
    u = middle*x - a1*y + v;
    v = input - a2*y;
    return y;
  }
};

// Fourth-order Butterworth sections. The greeting is shaped in-place on
// the playback worker only. It never changes hardware volume.
class Hello {
 public:
  void render(uint32_t call, unsigned rate, int16_t *pcm, unsigned n) {
    if (!call || (rate != 16000 && rate != 24000)) return;
    if (call != call_ || rate != rate_) {
      call_ = call;
      rate_ = rate;
      // Limit only the hello to 1380–3050 Hz. Reject interpolation
      // images of the narrowband decoder before they reach the mic.
      if (rate == 16000) {
        a_ = {0.628746121f, -1.160451843f, 0.354532641f};
        b_ = {0.775323333f, -1.430983605f, 0.670309726f};
        c_ = {0.17081092f, -0.39183416f, 0.07507784f};
        d_ = {0.23427750f, -0.53742422f, 0.47453421f};
      } else {
        a_ = {0.729492863f, -1.410321836f, 0.507649618f};
        b_ = {0.852416515f, -1.647968998f, 0.761697060f};
        c_ = {0.09092965f, -0.83981254f, 0.20353113f};
        d_ = {0.11859569f, -1.09533194f, 0.56971470f};
      }
    }
    for (unsigned i = 0; i < n; ++i) {
      const float high = b_.step<-1>(a_.step<-1>(pcm[i]));
      pcm[i] = sample(0.4f*d_.step<1>(c_.step<1>(high)));
    }
  }
 private:
  Biquad a_{}, b_{}, c_{}, d_{};
  uint32_t call_ = 0;
  unsigned rate_ = 0;
};

// During ordinary duplex replies leave two narrow listening bands outside
// the speaker's main energy. Run after resampling, directly on the same
// 16 kHz block that goes to the DAC. No queueing or hardware gain changes.
class ReplyLevel {
 public:
  void render(uint32_t call, int16_t *pcm, unsigned n, bool lower) {
    if (!call || !n) return;
    if (id_ != call) {
      *this = {};
      id_ = call;
    }
    // Ease down in just over 6 ms. Returning more slowly avoids a click
    // or a large jump at the end of a short utterance.
    const float target = lower ? .003f : 1.f;
    for (unsigned i = 0; i < n; ++i) {
      float x = pcm[i];
      for (auto &s : high_) x = s.step(x);
      for (auto &s : low_) x = s.step<1>(x);
      gain_ += std::clamp(target - gain_, -.01f, .0005625f);
      pcm[i] = sample(.995f * gain_ * x);
    }
  }

 private:
  uint32_t id_ = 0;
  float gain_ = 1;
  // 16 kHz, eighth-order elliptic, 0.32 dB ripple, 68 dB stop band.
  // Pair the 608 Hz speaker edge with the 488 Hz input below to leave
  // room for a soft vowel's second harmonic without thinning the whole
  // reply to the greeting bandwidth. Anti-imaging low-pass at 3290 Hz.
  Section high_[4]{
      {0.5480012298f, -1.094616532f, -1.214908481f, 0.4301000535f},
      {1.0f, -1.982614756f, -1.740858316f, 0.8369177580f},
      {1.0f, -1.968417048f, -1.885810852f, 0.9497823715f},
      {1.0f, -1.961559892f, -1.932485700f, 0.9880544543f}};
  Biquad low_[3]{
      {0.187901389f, -0.285403438f, 0.037008994f},
      {0.215734687f, -0.327679436f, 0.190618184f},
      {0.290185861f, -0.440763332f, 0.601506776f}};
};

// Only the input task owns these filters. Detect a low vowel or an upper
// fricative while the ADC confirms real speaker activity. This detector
// cannot cancel a response or grant a tool action.
class ReplyOverlap {
 public:
  bool detect(uint32_t call, int16_t *mr, unsigned n, int16_t *scratch,
              float mic, float reference, bool lower) {
    isolated_ = false;
    if (!call || !n || n > 512) return false;
    // A quiet speaker needs no overlap detection. Only check for
    // consonants which would disappear at the codec's sample rate.
    if (reference <= 7 && !lower) {
      id_ = 0;
      if (mic > 10) keep_consonants(mr, n, scratch, mic);
      return false;
    }
    const bool first = id_ != call;
    if (first) {
      *this = {};
      id_ = call;
    }
    auto initial = high_;
    float low = 0, high = 0, peak = 0;
    for (unsigned i = 0; i < n; ++i) {
      const float x = mr[2*i];
      peak = std::max(peak, std::abs(x));
      float l = rise_[1].step<-1>(rise_[0].step<-1>(x));
      const float h = high_.step(x);
      for (auto &s : low_) l = s.step(l);
      scratch[i] = sample(l);
      low += l*l;
      high += h*h;
    }
    const float l = std::sqrt(low/n), h = std::sqrt(high/n);
    // A sudden loud speaker onset can ring in the low-pass section for
    // one block even when the next block has no low-frequency energy.
    const float settled = 96.f + .0015f*mic + .006f*reference;
    const float low_floor = first ? std::max(settled, .031f*mic) : settled;
    // Hot far-end peaks can clip the local microphone. The resulting
    // harmonics are not evidence of another speaker. In that case wait
    // for a vowel, or for unclipped high-frequency evidence.
    const float high_floor = 36.f + .001f*mic + .002f*reference;
    const bool usable = mic < 12000 && (peak < 32760 || h > .022f*mic);
    const bool candidate = l > low_floor || (usable && h > high_floor);
    const bool strong = l > 1.65f*low_floor || (usable && h > 1.53f*high_floor);
    const bool overlap = reference > 7 && (strong || (previous_ && candidate));
    previous_ = candidate;
    // The outgoing speaker gain changes on the next playback block.
    // Preserve only the observed side bands during the DAC tail. Reuse
    // the hello scratch area, no additional buffered mic or delayed audio.
    // Keep the first candidate even when we require a second block to
    // confirm it. Only a confirmed overlap may lower the local reply.
    // The triggering capture already used one block. The DAC and ADC
    // pipelines can still carry the old level for three *more* 32 ms
    // blocks. Count all four, but stop isolating as soon as the reference
    // falls quiet. Never rearm this counter while ducking the same reply.
    if (reference > 7 && !lower && candidate) tail_ = overlap ? 4 : 1;
    isolated_ = tail_ && reference >= 8;
    if (tail_) {
      --tail_;
      if (isolated_) {
        const float lg = l > low_floor*.85f ? std::clamp(1450.f/(l+1), .65f, 11.f) : .18f;
        // Keep the consonant quieter than its vowel. Bringing both to
        // vowel level makes the start of a short question a noise burst.
        const float hg = usable && h > high_floor*.85f ? std::min(8.f, 355.f/(h+1)) : 0;
        for (unsigned i = 0; i < n; ++i) {
          const float z = initial.step(mr[2*i]);
          const float hiss = (i&1) ? 0 : ((i&2) ? -z : z);
          mr[2*i] = sample(lg*scratch[i] + hg*hiss);
          mr[2*i+1] = 0;
        }
      }
    }
    // After the DAC has really gone quiet, keep the first soft word
    // above the AFE suppression floor during its short echo hangover.
    if (lower && reference < 8 && mic > 3 && peak < 13300) {
      if (mic > 10) keep_consonants(mr, n, scratch, mic);
      const float boost = std::min(4.25f, 13300.f/(peak+1));
      for (unsigned i = 0; i < n; ++i) {
        mr[2*i] = sample(mr[2*i]*boost);
        mr[2*i+1] = 0;
      }
    }
    // Let the far end come back promptly after a false alarm. Renew the
    // window only while hearing the local talker, for at most another
    // half second after the DAC tail. Room noise cannot hold it forever.
    if (!lower) {
      renewed_ = 0;
      return overlap;
    }
    if (renewed_ >= 16) return false;
    ++renewed_;
    return overlap || (reference < 8 && (l > 86 || h > 24));
  }

  bool isolated() const { return isolated_; }

 private:
  // In a quiet speaker gap some Mandarin fricatives have almost all
  // their energy above the codec cutoff. Fold a bounded portion into
  // the speech band only on blocks dominated by that actual consonant.
  // Leave vowels, rumble, quiet rooms and ordinary mixed blocks alone.
  static void keep_consonants(int16_t *mr, unsigned n, int16_t *scratch, float mic) {
    if (n < 32) return;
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
    // This path adds to the original microphone, unlike the isolated
    // speaker-overlap path. A louder copy exaggerates a short /s/
    // relative to the following vowel after AFE gain and PCMU encoding.
    const float gain=std::min(1.85f, 50.f/(level+1));
    for (unsigned i=16; i<n; i+=2) {
      const auto value = (i&2) ? -int(scratch[i]) : int(scratch[i]);
      mr[2*i]=sample(mr[2*i]+gain*value);
    }
  }
  bool isolated_ = false;
  uint32_t id_ = 0;
  unsigned tail_ = 0, renewed_ = 0;
  // Exclude low rumble before comparing the lower band to its floor.
  Biquad rise_[2]{
      {0.947593632f, -1.893542341f, 0.896832188f},
      {0.977119398f, -1.952542620f, 0.955934973f}};
  bool previous_ = false;
  // Matching elliptic low-pass at 488 Hz, then a separate 5700 Hz
  // Butterworth high-pass for fricatives.
  Section low_[4]{
      {0.0004430281697f, -0.0005784105742f, -1.878927350f, 0.8850765824f},
      {1.0f, -1.881806970f, -1.906049967f, 0.9250154495f},
      {1.0f, -1.934294462f, -1.933652282f, 0.9647192359f},
      {1.0f, -1.945948958f, -1.953246951f, 0.9902267456f}};
  UpperBand high_;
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
    const float upper = consonants(mr, n, mic, reference);
    for (unsigned i = 0; i < n; ++i) {
      mr[2*i] = sample(keep*scratch[i] + upper*mr[2*i]);
      // Do not subtract the broadband speaker twice from this narrow band.
      mr[2*i+1] = 0;
    }
    return level > floor+55;
  }
 private:
  // The low band keeps vowels, but discards the soft hiss in e.g. "三".
  // During echo overlap only, translate the upper edge of the *actual*
  // 16 kHz input into the PCMU passband. Its energy can never trigger
  // overlap on its own. Reuse the input after extracting the vowel.
  static float consonants(int16_t *mr, unsigned n, float mic, float reference) {
    // Start from zero for each independent block. Skip the first ms.
    UpperBand filter;
    float sum = 0;
    for (unsigned i = 0; i < n; ++i) {
      const float v = filter.step(mr[2*i]);
      if (i>=16) sum += v*v;
      // A 4 kHz cosine is exactly {1,0,-1,0} at this sample rate.
      mr[2*i] = (i<16 || (i&1)) ? 0 : sample((i&2) ? -v : v);
    }
    const float rms = std::sqrt(sum/n);
    // A loud hello occupies a different band. Its overall mic level
    // can be two orders of magnitude above an overlapping /s/. Use the
    // measured upper band with a modest leakage allowance, increasing
    // the margin again for hot (potentially distorted) speaker returns.
    // Even a strong hiss remains bounded and has no vote in barge-in.
    const float floor = 5.f + .00125f*mic + .004f*reference +
                        .006f*std::max(0.f, mic-3600.f);
    return std::min(12.f, 220.f/(rms+1.f))*std::clamp((rms-floor)/5.f,0.f,1.f);
  }
  uint32_t call_ = 0;
  float x_ = 0, y_ = 0;
};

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
