// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstdint>

namespace pikoo::live_media {

// Compare the already reduced 128x96 RGB565 view with the last *submitted*
// picture. Two small maps in the PSRAM encoder slot, no frame copies or work
// on the LCD, camera or transport tasks. Each tile covers 4x4 pixels.
class SceneSampler {
 public:
  enum class Decision { Send, Refresh, Skip };
  void reset() { warm_=skips_=0; }

  Decision inspect(const uint8_t *rgb, uint32_t stamp, unsigned feedback, bool force) {
    unsigned strong=0, moving=0, accumulated=0;
    for (unsigned y=0;y<96;y+=4) {
      for (unsigned x=0;x<128;x+=4) {
        unsigned red=0,green=0,blue=0;
        int edge=0;
        for (unsigned j=0;j<4;++j) {
          auto p=rgb+((y+j)*128+x)*2;
          for (unsigned i=0;i<4;++i, p+=2) {
            const unsigned pixel=unsigned(p[0])*256+p[1];
            const int r=pixel>>11, g=(pixel>>5)&63, b=pixel&31;
            red+=r; green+=g; blue+=b;
            // Preserve a change in edge orientation even at equal mean colour.
            edge+=((i+2*j)&2 ? 1 : -1)*(r+g+b);
          }
        }
        const unsigned k=(y/4)*32+x/4;
        auto &next=tiles_[1-base_][k];
        next={uint8_t(red/2),uint8_t(green/4),uint8_t(blue/2),uint8_t(128+edge/8)};
        if (!warm_) continue;
        const auto &old=tiles_[base_][k];
        const auto delta=[](unsigned a,unsigned b){return a>b ? a-b : b-a;};
        const auto dr=delta(next.r,old.r), dg=delta(next.g,old.g), db=delta(next.b,old.b);
        const auto detail=delta(next.edge,old.edge);
        strong+=dr>=20 || dg>=20 || db>=20 || detail>=16;
        moving+=dr>=10 || dg>=10 || db>=10 || detail>=8;
        accumulated+=dr+dg+db;
      }
    }
    pending_stamp_=stamp;
    pending_feedback_=feedback;
    if (warm_<2 || force || strong || moving>=3 || accumulated>=768*9)
      return Decision::Send;
    // A receiver request or loss takes precedence over suppressing duplicates.
    // Elapsed time also covers adaptive pacing, frame expiry and clock wrap.
    if (feedback!=last_feedback_ || skips_>=2 || uint32_t(stamp-last_stamp_)>=2900)
      return Decision::Refresh;
    ++skips_;
    return Decision::Skip;
  }

  void submitted() {
    base_=1-base_;
    last_stamp_=pending_stamp_;
    last_feedback_=pending_feedback_;
    if (warm_<2) ++warm_;
    skips_=0;
  }

 private:
  struct Tile { uint8_t r,g,b,edge; };
  Tile tiles_[2][32*24]{};
  unsigned base_=0, warm_=0, skips_=0, last_feedback_=0, pending_feedback_=0;
  uint32_t last_stamp_=0, pending_stamp_=0;
};
static_assert(sizeof(SceneSampler)<7*1024);
} // namespace pikoo::live_media
