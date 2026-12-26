// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace pikoo::live_media {

// HD stills are deliberately not accepted here. Input is the validated LCD
// raster, with big-endian RGB565 pixels and a stride in bytes.
struct Preview {
  const uint8_t *pixels;
  size_t bytes, stride;
  unsigned width, height;
};

// Compact the private encoder copy in place. Average the nearest 2x2 footprint
// at each 7:4 sample centre. This removes sensor noise and aliasing *before*
// the software H.264 encoder spends its time and RTP packets on them.
template<unsigned Width>
inline void reduce_rgb565(const uint8_t *p, uint8_t *out) {
  static_assert(Width==224 || Width==320);
  constexpr unsigned stride=Width*2;
  // The first pixel of the 2x2 footprint centered at (x+.5)*Width/128.
  const auto start=[](unsigned i){ return ((2*i+1)*Width-128)/256; };
  // Four RGB565 samples fit in separate lanes B[0:6], R[11:17], G[21:28].
  constexpr uint32_t lanes=0x07e0f81f;
  auto unpack=[](const uint8_t *src) {
    const uint32_t rgb=uint32_t(src[0])*256+src[1];
    return ((rgb<<16)|rgb)&lanes;
  };
  for (unsigned y=0;y<96;++y) {
    auto row=p+start(y)*stride;
    auto dst=out+y*256;
    for (unsigned x=0;x<128;++x) {
      auto src=row+start(x)*2;
      const auto sum=unpack(src)+unpack(src+2)+unpack(src+stride)+unpack(src+stride+2);
      const auto rounded=((sum+2u*((1u<<21)|(1u<<11)|1u))>>2)&lanes;
      const uint16_t rgb=uint16_t(rounded|(rounded>>16));
      dst[2*x]=uint8_t(rgb>>8);
      dst[2*x+1]=uint8_t(rgb);
    }
  }
}

inline bool reduce_for_call(uint8_t *p,size_t bytes) {
  if (!p || bytes!=224*168*2) return false;
  reduce_rgb565<224>(p,p);
  return true;
}

inline bool valid_preview(const Preview &v) {
  return v.pixels && ((v.width==224 && v.height==168) ||
                       (v.width==320 && v.height==240)) &&
         v.stride==v.width*2 && v.bytes==v.stride*v.height;
}

inline bool i420(const Preview &in, uint8_t *out, size_t capacity) {
  const unsigned w = in.width, h = in.height;
  if (!in.pixels || !out || !((w == 128 && h == 96) || (w == 224 && h == 168) || (w == 320 && h == 240)) ||
      in.stride < w * 2 || in.stride > in.bytes / h || capacity < w*h*3/2)
    return false;
  auto u = out + w*h;
  auto v = u + w*h/4;
  for (unsigned y=0; y<h; y+=2) {
    for (unsigned x=0; x<w; x+=2) {
      int sr=0, sg=0, sb=0;
      for (unsigned dy=0; dy<2; ++dy) {
        auto p = in.pixels + (y+dy)*in.stride + x*2;
        for (unsigned dx=0; dx<2; ++dx, p+=2) {
          const unsigned pixel = unsigned(p[0]) * 256 + p[1];
          int r=(pixel>>11), g=(pixel>>5)&63, b=pixel&31;
          r = (r<<3)|(r>>2);
          g = (g<<2)|(g>>4);
          b = (b<<3)|(b>>2);
          out[(y+dy)*w+x+dx] = 16 + (66*r+129*g+25*b+128)/256;
          sr+=r; sg+=g; sb+=b;
        }
      }
      // BT.601 limited range, one chroma pair per two rows and columns.
      *u++ = (128*1024 - 38*sr - 74*sg + 112*sb + 512)/1024;
      *v++ = (128*1024 + 112*sr - 94*sg - 18*sb + 512)/1024;
    }
  }
  return true;
}

// A resumed stream must start with an independently decodable access unit.
inline bool independent(const uint8_t *p, size_t n) {
  if (!p || n < 5) return false;
  bool sps = false, pps = false;
  for (size_t i=2; i+2<n; ++i) {
    if (p[i] != 1 || p[i-1] || p[i-2]) continue;
    if (p[i+1] & 0x80) return false;
    switch (p[i+1] & 31) {
      case 7: sps = true; break;
      case 8: pps = sps; break;
      case 5: return sps && pps;
      case 1: return false;
    }
  }
  return false;
}

// The peer reports progress in 20 ms packets. A large sequence distance
// includes the return trip. It warrants pacing pictures, never changing
// microphone timing or revoking the user's camera grant.
struct MediaPressure {
  static constexpr unsigned SlowPackets = 40, RecoveryMs = 2100;
  std::atomic<uint32_t> lag_at{};
  std::atomic<uint32_t> write_at{};
  std::atomic<bool> busy_core{};
  std::atomic<bool> background_http{};
  void feedback(uint32_t now, unsigned behind) {
    if (behind >= SlowPackets) lag_at = now ? now : UINT32_MAX;
  }
  bool space_frames(uint32_t now) const {
    const auto last = lag_at.load();
    return busy_core || background_http || (last && now - last < RecoveryMs);
  }
  // Only a measured blocked proxy write, not RTCP jitter or CPU pressure,
  // warrants a little longer to drain the mic ring with the encoder paused.
  bool draining_write(uint32_t now) const {
    const auto last = write_at.load();
    return last && now - last < 760;
  }
  // Only stretch a non-burst poll with room for another pass before
  // the next capture deadline. Never add a wait to a late capture.
  unsigned poll_rest_ms(int32_t until, bool burst) const {
    if (!burst && until > 18 && background_http) return 12;
    if (!burst && until > 12) return 7;
    return busy_core && until > 8 ? 4 : 1;
  }
};
inline MediaPressure media_pressure;

// The session samples independent idle pulses. Missing one scheduling
// window only slows preview. Prolonged starvation revokes video ahead of
// the 10 second task watchdog, without changing its configuration.
struct IdlePressure {
  uint64_t last[2]{};
  uint64_t ease_until=0;
  void start(uint64_t t) { last[0]=last[1]=t; ease_until=0; }
  // Either core can run a cold request. Keep 120 ms of headroom before
  // the preview guard. One stale pulse withdraws the loan on both cores.
  bool http_room(uint64_t now) const {
    return now>=last[0] && now-last[0]<480 && now>=last[1] && now-last[1]<480;
  }
  bool sender_busy(uint64_t now) const { return now>=last[1] && now-last[1]>=1100; }
  unsigned sample(uint64_t now,bool core0,bool core1) {
    if (core0 || now<last[0]) last[0]=now;
    if (core1 || now<last[1]) last[1]=now;
    uint64_t lag=now-(last[0]<last[1]?last[0]:last[1]);
    if (lag>=600) ease_until=now+250;
    if (lag>=3500) return 2;
    return now<ease_until ? 1 : 0;
  }
};

// Only the session owner grants camera access. Queue entries carry a copy of
// these numbers and must be checked again on submission to the transport.
struct Permit {
  uint32_t call = 0, lens = 0, capture = 0;
};

class Share {
 public:
  enum class State { Off, Starting, Active, Suspended };
  void begin(uint32_t call, bool requested) {
    end();
    if (!call) return;
    current_.call = call;
    retried_ = false;
    shared_ = false;
    if (requested) start();
  }
  void end() {
    off();
    current_.call = 0;
  }
  void off() {
    ++current_.lens;
    healthy_since_ = 0;
    state_ = State::Off;
  }
  bool toggle(uint32_t call, bool available) {
    if (!call || current_.call != call) return false;
    if (state_ != State::Off) off();
    else if (available) start();
    else return false;
    return true;
  }
  bool ready(Permit p) {
    if (!matches(p) || state_ != State::Starting) return false;
    state_ = State::Active;
    return true;
  }
  bool sendable(Permit p) const { return state_ == State::Active && matches(p); }
  bool sent(Permit p) {
    if (!sendable(p)) return false;
    shared_ = true;
    return true;
  }
  void overload(Permit p) {
    if (!matches(p) || state_ == State::Off || state_ == State::Suspended) return;
    off();
    if (shared_ && !retried_) state_ = State::Suspended;
  }
  bool recover(uint32_t call, uint64_t now_ms, bool healthy) {
    if (call != current_.call || state_ != State::Suspended) return false;
    if (!healthy) { healthy_since_=0; return false; }
    if (!healthy_since_) healthy_since_=now_ms;
    if (now_ms < healthy_since_ || now_ms - healthy_since_ < 5000) return false;
    retried_=true;
    start();
    return true;
  }
  State state() const { return state_; }
  Permit permit() const { return current_; }
 private:
  bool matches(Permit p) const {
    return current_.call && p.call==current_.call && p.lens==current_.lens &&
           p.capture==current_.capture;
  }
  void start() {
    ++current_.lens;
    ++current_.capture;
    state_ = State::Starting;
  }
  State state_ = State::Off;
  Permit current_;
  uint64_t healthy_since_ = 0;
  bool retried_ = false, shared_ = false;
};

} // namespace pikoo::live_media
