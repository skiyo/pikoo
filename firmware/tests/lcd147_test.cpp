// SPDX-License-Identifier: Apache-2.0
#include "lcd147_render.hpp"
#include "photo_text.hpp"
#include <cassert>
#include <cstdio>
#include <vector>
#include <string>

using namespace board::lcd147;
using namespace board::lcd147::render;

int main() {
  std::vector<uint16_t> pixels(320 * 240);
  for (size_t i = 0; i < pixels.size(); ++i)
    pixels[i] = uint16_t(i * 31);
  const Frame frame{pixels.data(), 320, 240, 320};
  for (int angle : {0, 90, 180, 270}) {
    const Panel size = panel(angle);
    const Rect area = content(size), image = fit(viewport(size), frame);
    assert(image.width * 3 == image.height * 4);
    if (size.width == 320)
      assert(image.x == 2 && image.width == 224 && image.height == 168);
    const Rect answer{0, 50, size.width, size.height - 50};
    const PhotoText text(std::string(400, 'A'), size.width, size.height, answer.y);
    assert(text.count);
    for (size_t i = 0; i < text.count; ++i) {
      const auto &g = text.glyphs[i];
      assert(answer.contains({g.x + (g.code < 256 ? 7 : 15), g.y + 15}));
    }
    const PhotoText chinese(u8"这是一只小蜗牛。它的背上有一个漂亮的壳。", size.width,
                            size.height, answer.y);
    assert(chinese.count > 14);
    for (size_t i = 0; i < chinese.count; ++i) {
      const auto &g = chinese.glyphs[i];
      assert(answer.contains({g.x + 15, g.y + 15}));
    }
    VoiceWave wave;
    for (auto status : {"CONNECTING", "LISTENING", "THINKING", "SPEAKING"}) {
      View v{angle, Screen::Status, name("Didi"), {}, true, true, false};
      std::snprintf(v.title.data(), v.title.size(), "%s", status);
      wave.update(v, .2f, 50000);
      View next = v;
      wave.update(next, 1.f, 300000);
      assert(v.animated() && next.same_layout(v) && !(next == v));
      const int cx = size.width / 2, cy = size.height / 2;
      auto pixel = [&](const View &view, int x, int y) {
        return artwork({x,y}, size, view, {}, {}, false);
      };
      assert(pixel(v, cx, cy) != Background);
      for (int x = 0; x < size.width; ++x) {
        for (int y = 0; y < size.height; ++y) {
          if (std::abs(y - cy) >= WaveRadius)
            assert(pixel(v, x, y) == pixel(next, x, y));
          if (size.width == 320 && x >= area.width && y < 48) {
            View photo = v;
            photo.screen = Screen::Review;
            const auto icon = pixel(photo, x, y);
            assert(pixel(v, x, y) == (icon == Rail ? Background : icon));
          }
        }
      }
      if (size.width == 320)
        for (int y = 48; y < size.height; ++y)
          assert(pixel(v, 270, y) == Background);
    }
    for (Screen state : {Screen::Preview, Screen::Review, Screen::Sending,
                         Screen::Answer, Screen::Status}) {
      View view{angle, state, name("EXTRA LONG NAME"), {}, true, true, false};
      std::snprintf(view.countdown.data(), view.countdown.size(), "30");
      std::snprintf(view.title.data(), view.title.size(), "VISION UNAVAILABLE");
      int save = 0, send = 0, shutter = 0, cancel = 0, retake = 0;
      for (int u = 0; u < 172; ++u) {
        for (int v = 0; v < 320; ++v) {
          const auto p = *map_touch(angle, u, v);
          const auto action = touch_action(size, state, p);
          if (area.contains(p))
            assert(action == Action::None);
          send += action == Action::Send;
          save += action == Action::Save;
          retake += action == Action::Retake;
          cancel += action == Action::Cancel;
          shutter += action == Action::Shutter;
          const auto pixel = artwork(p, size, view, frame, image, false);
          if (image.contains(p) && state != Screen::Status && state != Screen::Answer) {
            const int x = (p.x - image.x) * frame.width / image.width;
            const int y = (p.y - image.y) * frame.height / image.height;
            assert(pixel == pixels[y * frame.stride + x]);
          }
        }
      }
      assert(save == (state == Screen::Review
                          ? button(size, state, Action::Save).width *
                                button(size, state, Action::Save).height
                          : 0));
      assert((save > 0) == (state == Screen::Review));
      assert(send == (state == Screen::Review ? button(size, state, Action::Send).width *
             button(size, state, Action::Send).height : 0));
      assert((retake > 0) == (state == Screen::Review));
      assert((shutter > 0) == (state == Screen::Preview));
      assert((cancel > 0) == (state == Screen::Preview || state == Screen::Review ||
                              state == Screen::Sending));
    }
  }
  std::puts("PASS: LCD147 image integrity, answer bounds and touch actions in all rotations");
}
