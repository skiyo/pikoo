// SPDX-License-Identifier: Apache-2.0
#include "lcd147_render.hpp"
#include <cassert>
#include <cstdio>
using namespace board::lcd147;
using namespace board::lcd147::render;

static void shared_preview(int rotation) {
  // The camera badge is static even while audio and the scene keep changing.
  static uint16_t pixels[224 * 168];
  const Frame image{pixels, 224, 168, 224, true};
  VoiceWave wave;
  View first{rotation, Screen::Preview, {}, {}, true, true, false};
  first.ui.talking = true;
  wave.update(first, .1f, 0);
  assert(qvga_preview(first, image, 1));
  for (int i = 1; i <= 32; ++i) {
    View next = first;
    wave.update(next, .9f, i * 120000);
    assert(qvga_preview(next, image, i + 1) && first == next);
  }
  auto changed = first;
  changed.microphone = true;
  assert(preview_header_only(first, changed) == landscape(panel(rotation)));
  changed = first;
  changed.ui.talking = false;
  assert(!(changed == first) && !preview_header_only(first, changed));
  changed = first;
  changed.screen = Screen::Answer;
  wave.update(changed, .9f, 120000);
  assert(changed.phase != 0);
}

int main() {
  for (int rotation : {0,90,180,270}) {
    shared_preview(rotation);
    auto p=panel(rotation);
    unsigned snaps=0, backs=0, speaks=0, sends=0;
    for (int y=0;y<p.height;++y) for (int x=0;x<p.width;++x) {
      const Point pt{x,y};
      auto a=touch_action(p,Screen::Preview,pt);
      auto b=touch_action(p,Screen::Review,pt);
      auto c=touch_action(p,Screen::Answer,pt);
      assert(a==Action::Snap || a==Action::None);
      assert(b==Action::Confirm || b==Action::Retake || b==Action::None);
      assert(c==Action::Continue || c==Action::Retake || c==Action::None);
      if (content(p).contains(pt)) assert(a==Action::None && b==Action::None && c==Action::None);
      if (a==Action::Snap) ++snaps;
      if (b==Action::Confirm) ++sends;
      if (c==Action::Retake) ++backs;
      if (c==Action::Continue) ++speaks;
    }
    assert(snaps>3000 && backs>2200 && speaks>2200 && sends>2500);
  }
  puts("Video controls and album boundaries passed all four orientations");
}
