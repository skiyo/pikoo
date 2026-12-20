// SPDX-License-Identifier: Apache-2.0
#include "lcd147.hpp"
#include <cassert>
#include <cstdio>
using namespace board::lcd147;

int main() {
  for (int rotation : {0,90,180,270}) {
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
