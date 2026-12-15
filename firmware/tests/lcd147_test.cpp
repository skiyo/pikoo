// SPDX-License-Identifier: Apache-2.0
#include "lcd147_render.hpp"
#include "jd9853_backlight.hpp"
#include "photo_text.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <vector>
#include <string>

using namespace board::lcd147;
using namespace board::lcd147::render;

// The host binary does not link the panel font. Use a synthetic 16-row
// glyph at the first code point (space) to exercise actual strip clipping.
namespace board::lcd147 {
const uint8_t photo_font[32] = {
    128, 0, 64, 0, 32, 0, 16, 0, 8, 0, 4, 0, 2, 0, 1, 0,
    1, 0, 2, 0, 4, 0, 8, 0, 16, 0, 32, 0, 64, 0, 128, 0};
}

// Model a pulled-up backlight input with sleep isolation. Stopping PWM
// on its own goes dark while awake but floats high during light sleep.
struct TestLightPin {
  bool asleep = false, held = false, fail_hold = false, fail_pwm = false;
  int percent = 0, changes = 0;
  bool low() const { return held || (!asleep && !percent); }
  bool clamp_low() {
    ++changes;
    percent = 0;
    return held = !fail_hold;
  }
  bool pwm(int value) {
    ++changes;
    if (fail_pwm) return false;
    held = false;
    percent = value;
    return true;
  }
};

static void backlight_sleep_test() {
  Backlight<TestLightPin> lamp;
  auto &pin = lamp.pin;
  pin.asleep = true;
  assert(!pin.low()); // previous zero-duty behavior, no hold
  pin.asleep = false;
  assert(lamp.blank() && lamp.held_low());
  for (int i = 0; i < 500; ++i) {
    int changes = pin.changes;
    pin.asleep = true;
    assert(lamp.blank() && lamp.held_low() && !lamp.visible());
    assert(lamp.brightness(70) && lamp.held_low());
    pin.asleep = false;
    assert(lamp.brightness(65) && lamp.held_low()); // before first full frame
    assert(pin.changes == changes);
    assert(lamp.present(65) && lamp.visible() && !pin.low());
    assert(lamp.present(65) && pin.changes == changes + 1);
    assert(lamp.brightness(0) && lamp.held_low());
    assert(lamp.brightness(45) && lamp.visible());
    assert(lamp.blank() && lamp.held_low());
  }
  pin.fail_pwm = true;
  assert(!lamp.present(70) && lamp.held_low() && !lamp.visible());
  pin.fail_pwm = false;
  assert(lamp.present(70));
  pin.fail_hold = true;
  assert(!lamp.blank() && !lamp.held_low() && !lamp.visible());
  pin.fail_hold = false;
  assert(lamp.blank() && lamp.held_low() && lamp.errors == 2);
  std::puts("PASS: 500 LCD backlight sleep, first-frame and failure cycles");
}

int main() {
  backlight_sleep_test();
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
    // An updated viewfinder must match a full redraw, including byte order.
    // Use padding to catch a mistaken assumption of tightly packed rows.
    const View preview{angle, Screen::Preview, name("Pikoo"), {}, true, true, false};
    assert(qvga_preview(preview, frame, 1));
    assert(!qvga_preview(preview, {}, 1) && !qvga_preview(preview, frame, 0));
    assert(!qvga_preview(preview, {pixels.data(),320,240,319}, 1));
    assert(!qvga_preview(preview, {pixels.data(),160,120,320}, 1));
    View changed = preview;
    changed.sample = true;
    assert(!qvga_preview(changed, frame, 1));
    changed.sample = false;
    changed.screen = Screen::Review;
    assert(!qvga_preview(changed, frame, 1));
    std::vector<uint16_t> padded(327 * 240);
    for (size_t i = 0; i < padded.size(); ++i) padded[i] = uint16_t(13 * i);
    const Frame source{padded.data(), 320, 240, 327};
    for (int y = image.y; y < image.y + image.height; y += TransferRows) {
      const int rows = std::min(TransferRows, image.y + image.height - y);
      std::vector<uint16_t> strip(rows * image.width);
      preview_rows(strip.data(), source, size, y, rows);
      for (int j = 0; j < rows; ++j)
        for (int x = 0; x < image.width; ++x)
          assert(strip[j * image.width + x] ==
                 __builtin_bswap16(artwork({x + image.x, y + j}, size,
                                           preview, source, image, false)));
    }
    // A shared reversal in both renderers would pass the equality test above.
    // Check left/right and top/bottom against the source in each screen mode.
    for (int corner = 0; corner < 4; ++corner) {
      const int x = (corner & 1) ? image.width - 1 : 0;
      const int y = (corner & 2) ? image.height - 1 : 0;
      const auto expected = padded[(y * source.height / image.height) * source.stride +
                                   x * source.width / image.width];
      const Point p{x + image.x, y + image.y};
      assert(artwork(p, size, preview, source, image, false) == expected);
      assert(artwork(p, size, changed, source, image, false) == expected);
    }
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
    // Splitting a 16-pixel glyph or the last partial strip must not change
    // the rendered text or write outside the DMA buffer in any rotation.
    static_assert(TransferRows * 320 * sizeof(uint16_t) <= 4096);
    std::vector<uint16_t> expected(size.width * size.height);
    const PhotoText sample(" ", size.width, size.height, answer.y);
    sample.draw(expected.data(), size.width, 0, size.height, 0xffff);
    assert(std::count(expected.begin(), expected.end(), 0xffff) == 16);
    std::vector<uint16_t> actual;
    for (int y = 0; y < size.height; y += TransferRows) {
      const int count = std::min(TransferRows, size.height - y);
      std::vector<uint16_t> strip(size.width * count);
      sample.draw(strip.data(), size.width, y, count, 0xffff);
      actual.insert(actual.end(), strip.begin(), strip.end());
    }
    assert(expected == actual);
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
      View silent = view;
      view.microphone = true;
      assert(!view.same_layout(silent));
      assert(header({size.width == 320 ? 240 : 97, size.width == 320 ? 34 : 24}, size, view)
             == 0xF9E8);
      std::snprintf(view.title.data(), view.title.size(), "VISION UNAVAILABLE");
      int save = 0, library = 0, cancel = 0, retake = 0;
      for (int u = 0; u < 172; ++u) {
        for (int v = 0; v < 320; ++v) {
          const auto p = *map_touch(angle, u, v);
          const auto action = touch_action(size, state, p);
          if (area.contains(p))
            assert(action == Action::None);
          save += action == Action::Save;
          retake += action == Action::Retake;
          cancel += action == Action::Cancel;
          library += action == Action::Library;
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
      assert((retake > 0) == (state == Screen::Review || state == Screen::Answer));
      assert((library > 0) == (state == Screen::Preview));
      assert((cancel > 0) == (state == Screen::Preview || state == Screen::Review ||
                              state == Screen::Answer || state == Screen::Sending));
      if (state == Screen::Review || state == Screen::Preview) {
        auto hint = size.width == 320 ? Point{296, 118} : Point{143, 264};
        assert(touch_action(size, state, hint) == Action::None);
      }
    }
  }
  std::puts("PASS: LCD147 image integrity, answer bounds and touch actions in all rotations");
}
