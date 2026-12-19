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
  assert(dimmed(70) == 14 && dimmed(1) == 1 && dimmed(0) == 0);
  Gesture g;
  auto tick = [&](bool down, char key, uint64_t rev = 1, int x = 12) {
    return g.update(down, {x, 20}, key, rev, true);
  };
  assert(!tick(true, 'o') && !tick(false, 0));
  assert(!tick(true, 'o') && tick(false, 0) == 'o');
  assert(!tick(true, 'o') && !tick(true, 0) && !tick(true, 'o') &&
         !tick(false, 0));
  assert(!tick(true, 'o') && !tick(false, 0, 2));
  assert(!tick(true, 'o'));
  g.cancel();
  assert(!tick(false, 0));
  assert(!tick(true, 0) && !tick(true, 0, 1, 80) && tick(false, 0) == '<');
  assert(!tick(true, 'd') && !tick(true, 0, 1, 80) && !tick(false, 0));
  ShutterLatch press;
  for (int i = 0; i < 500; ++i) {
    // A deferred sample during a codec change is neither UP nor a new
    // gesture, even if the finger stays on the same confirmation button.
    assert(!tick(true, 's'));
    press.press(true);
    g.cancel();
    press.reject();
    assert(!tick(true, 's') && !tick(false, 0) && !press.release());
    assert(!tick(true, 's') && tick(false, 0) == 's');
    press.press(false); // first K3 wakes the screen
    assert(!press.release());
    press.press(true);
    press.reject(); // overlapping touch, even if released first
    assert(!press.release());
    press.press(true);
    assert(press.release() && !press.release());
  }
  assert(!map_touch(90, 172, 0) && !map_touch(90, 0, 320));
  TouchBackoff link{};
  assert(!link.skip_idle(0, false));
  link.released(5);
  assert(link.skip_idle(20, false) && !link.skip_idle(20, true));
  assert(!link.skip_idle(21, false));
  link.clear();
  assert(!link.failed(12) && !link.due(31) && link.due(32));
  link.clear();
  for (auto at : {0u, 100u, 300u, 700u, 1500u}) {
    assert(link.due(at) && !link.failed(at));
    assert(!link.due(at + 1) && !link.failed(at + 1));
  }
  assert(link.failed(3100));
  link.clear();
  assert(link.due(3101) && !link.misses);
  // Physical targets TL, TR, BL, BR and centre on the 30499 panel.
  // These samples must stay independent of the coordinate transform.
  const Calibration measured{{{36, 12}, {33, 298}, {159, 8}, {156, 312}, {83, 167}}};
  assert(measured.candidate(90) == 0);
  assert(measured.candidate(270) == 3);
  const auto shutter = *map_touch(90, 64, 274);
  assert(touch_action(panel(90), Screen::Preview, shutter) == Action::Snap);
  const auto image = *map_touch(90, 107, 45);
  assert(touch_action(panel(90), Screen::Preview, image) == Action::None);
  assert(touch_action(panel(90), Screen::Review, shutter) == Action::Confirm);
  for (auto a : {0, 90, 180, 270}) {
    const Point pt = *map_touch(a, 37, 12);
    const Point expected = a == 0 ? Point{37, 307} : a == 90 ? Point{12, 37}
                           : a == 180 ? Point{134, 12} : Point{307, 134};
    assert(pt.x == expected.x && pt.y == expected.y);
  }
  for (int a : {0, 90, 180, 270}) {
    Calibration probe{};
    auto size = panel(a);
    for (int x = 0; x < 172; x++)
      for (int y = 0; y < 320; y++) {
        auto p = *map_touch(a, x, y);
        for (int i = 0; i < 5; i++) {
          auto q = calibration_point(size, i);
          if (q.x == p.x && q.y == p.y)
            probe.raw[i] = {x, y};
        }
        for (auto page :
             {Screen::Grid, Screen::Picture, Screen::Delete, Screen::Confirm}) {
          std::string_view keys = page == Screen::Grid      ? "cw<>"
                                  : page == Screen::Delete  ? "dfzx"
                                  : page == Screen::Confirm ? "x"
                                                            : "mid";
          auto key = hit(size, page, p, keys, 15);
          if (page != Screen::Grid && viewport(size).contains(p))
            assert(!key);
          if (p.y < 26 && (!landscape(size) || p.x >= 228))
            assert(!key);
          int hits = 0;
          for (int n = 0; n < int(keys.size()); ++n)
            hits += inside(shelf_key(size, page, n, int(keys.size())), p);
          if (page == Screen::Grid)
            for (int n = 0; n < 4; n++)
              hits += tile(size, n).contains(p);
          assert(hits == int(bool(key)));
        }
      }
    assert(probe.candidate(a) == 0);
    probe.raw[4] = {0, 0};
    assert(probe.candidate(a) == -1);
  }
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
    const View preview{angle, Screen::Preview, {}, {}, true, true, false};
    assert(qvga_preview(preview, frame, 1));
    assert(!qvga_preview(preview, {}, 1) && !qvga_preview(preview, frame, 0));
    assert(!qvga_preview(preview, {pixels.data(),320,240,319}, 1));
    assert(!qvga_preview(preview, {pixels.data(),160,120,320}, 1));
    View changed = preview;
    changed.title[0] = 'L';
    assert(changed == preview); // The voice state label is hidden while framing.
    changed.microphone = true;
    assert(!(changed == preview));
    assert(preview_header_only(preview, changed) == landscape(size));
    changed.ui.pressed = 'o';
    assert(!preview_header_only(preview, changed));
    View review = preview;
    review.screen = Screen::Review;
    for (const auto next : {Screen::Sending, Screen::Answer, Screen::Review}) {
      View progress = review;
      progress.screen = next;
      progress.wifi = false;
      progress.microphone = true;
      progress.ui.transfer = Transfer::Recognizing;
      progress.ui.talking = true;
      assert(photo_rail_only(review, progress, 5, 5) == landscape(size));
      if (landscape(size)) {
        // A partial update may not leave even one stale pixel outside the rail.
        for (int y = 0; y < size.height; ++y)
          for (int x = 0; x < area.width; ++x)
            assert(artwork({x, y}, size, review, frame, image, false) ==
                   artwork({x, y}, size, progress, frame, image, false));
      }
      assert(!photo_rail_only(review, progress, 4, 5));
      assert(!photo_rail_only(review, progress, 0, 0));
      assert(!photo_rail_only(preview, progress, 5, 5));
      progress.sample = true;
      assert(!photo_rail_only(review, progress, 5, 5));
      progress.sample = false;
      progress.rotation = (angle + 180) % 360;
      assert(!photo_rail_only(review, progress, 5, 5));
    }
    changed = preview;
    changed.sample = true;
    assert(!qvga_preview(changed, frame, 1));
    changed.sample = false;
    changed.screen = Screen::Review;
    assert(!qvga_preview(changed, frame, 1));
    std::vector<uint16_t> padded(327 * 240);
    for (size_t i = 0; i < padded.size(); ++i) padded[i] = uint16_t(13 * i);
    for (const Frame source : {Frame{padded.data(), 320, 240, 327},
                               Frame{padded.data(), 320, 240, 320, true},
                               Frame{padded.data(), 224, 168, 231},
                               Frame{padded.data(), 224, 168, 231, true},
                               Frame{padded.data(), 224, 168, 224, true}}) {
      assert(qvga_preview(preview, source, 1));
      const int batch = TransferRows * 320 / image.width;
      // Landscape uses nine full windows and a tail, portrait five and
      // a tail. The recovery JPEG uses the same destination windows.
      int windows = 0, sent = 0;
      for (int y = image.y; y < image.y + image.height; y += batch) {
        const int rows = std::min(batch, image.y + image.height - y);
        assert(rows * image.width * sizeof(uint16_t) <= 7680);
        ++windows;
        sent += rows * image.width;
        std::vector<uint16_t> strip(rows * image.width);
        preview_rows(strip.data(), source, size, y, rows);
        for (int j = 0; j < rows; ++j)
          for (int x = 0; x < image.width; ++x)
            assert(strip[j * image.width + x] ==
                   __builtin_bswap16(artwork({x + image.x, y + j}, size,
                                             preview, source, image, false)));
      }
      if (size.width == 320)
        assert(windows == 10 && sent == 224 * 168);
      else
        assert(windows == 6 && sent == 168 * 126);
      // A shared reversal in both renderers would pass the equality test above.
      // Check left/right and top/bottom against the source in each screen mode.
      for (int corner = 0; corner < 4; ++corner) {
        const int x = (corner & 1) ? image.width - 1 : 0;
        const int y = (corner & 2) ? image.height - 1 : 0;
        const auto expected = padded[(y * source.height / image.height) * source.stride +
                                     x * source.width / image.width];
        const Point p{x + image.x, y + image.y};
        const auto color = source.wire_order ? __builtin_bswap16(expected) : expected;
        assert(artwork(p, size, preview, source, image, false) == color);
        assert(artwork(p, size, changed, source, image, false) == color);
      }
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
    static_assert(TransferRows * 320 * sizeof(uint16_t) <= 7680);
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
      View v{angle, Screen::Status, {}, {}, true, true, false};
      std::snprintf(v.title.data(), v.title.size(), "%s", status);
      wave.update(v, .2f, 50000);
      View next = v;
      wave.update(next, 1.f, 300000);
      assert(v.animated() && next.same_layout(v) && !(next == v));
      const int cx = size.width / 2, cy = size.height / 2;
      auto pixel = [&](const View &view, int x, int y) {
        return artwork({x,y}, size, view, {}, {}, false);
      };
      if (std::string_view(status) != "CONNECTING")
        assert(pixel(v, cx, cy) != Background);
      for (int x = 0; x < size.width; ++x) {
        for (int y = 0; y < size.height; ++y) {
          if (std::abs(y - cy) >= WaveRadius)
            assert(pixel(v, x, y) == pixel(next, x, y));
          if (size.width == 320 && x >= area.width && y < 26) {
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
    // All transfer feedback stays inside a single small non-interactive
    // rectangle. A changed header or pressed cancel key must still repaint.
    {
      View base{angle, Screen::Sending, {}, {}, true, true, false};
      auto badge = transfer_panel(size);
      VoiceWave wave;
      assert(sector(0, -22) == 0 && sector(22, 0) == 16 &&
             sector(0, 22) == 32 && sector(-22, 0) == 48);
      for (auto phase : {Transfer::Connecting, Transfer::Uploading, Transfer::Recognizing}) {
        auto next = base;
        next.ui.transfer = phase;
        next.ui.percent = phase == Transfer::Uploading ? 50 : 0;
        wave.update(next, 0, 480000);
        assert(!(next == base) && transfer_only(base, next));
        auto still = next;
        wave.update(still, 0, 0);
        int changed = 0;
        for (int y = 0; y < size.height; ++y)
          for (int x = 0; x < size.width; ++x) {
            const Point p{x, y};
            if (badge.contains(p)) {
              assert(!area.contains(p) && !hit(size, Screen::Sending, p));
              changed += controls(p, size, next) != controls(p, size, still);
            } else {
              assert(controls(p, size, next) == controls(p, size, base));
            }
          }
        assert(changed > 0);
        next.ui.pressed = 'x';
        assert(!transfer_only(base, next));
        next.ui.pressed = 0;
        next.wifi = false;
        assert(!transfer_only(base, next));
      }
      base.ui.transfer = Transfer::Uploading;
      int previous = 0;
      for (int percent = 0; percent <= 100; ++percent) {
        base.ui.percent = percent;
        int lit = 0, total = 0;
        for (int y = -25; y <= 25; ++y)
          for (int x = -25; x <= 25; ++x) {
            const int r = x*x + y*y;
            if (r <= 400 || r > 625) continue;
            ++total;
            lit += controls({badge.x + 28 + x, badge.y + 28 + y}, size, base) == Accent;
          }
        assert(lit >= previous && (percent || !lit));
        if (percent == 50) assert(lit * 2 == total);
        if (percent == 100) assert(lit == total);
        previous = lit;
      }
    }
    for (Screen state : {Screen::Preview, Screen::Review, Screen::Sending,
                         Screen::Answer, Screen::Status}) {
      View view{angle, state, {}, {}, true, true, false};
      View silent = view;
      view.microphone = true;
      assert(!view.same_layout(silent));
      assert(header({size.width - 78, 14}, size, view) == Coral);
      std::snprintf(view.title.data(), view.title.size(), "VISION UNAVAILABLE");
      if (state == Screen::Review) {
        // The check lights up after review without any SD prerequisites.
        const auto b = button(size, state, Action::Confirm);
        Point centre{b.x + b.width / 2, b.y + b.height / 2};
        const Point check{centre.x + 8, centre.y - 4};
        const Point face{centre.x - 17, centre.y};
        view.fade = 0;
        assert(controls(face, size, view) == Key && controls(check, size, view) == Muted);
        view.fade = 6;
        assert(controls(face, size, view) == Accent && controls(check, size, view) == Background);
        view.ui.pressed = 'y';
        assert(controls(face, size, view) == Blue && controls(check, size, view) == White);
        view.ui.pressed = 0;
        assert(hit(size, state, check) == 'y' && hit(size, state, face) == 'y');
      }
      int confirms = 0, library = 0, cancel = 0, retake = 0;
      for (int u = 0; u < 172; ++u) {
        for (int v = 0; v < 320; ++v) {
          const auto p = *map_touch(angle, u, v);
          const auto action = touch_action(size, state, p);
          if (area.contains(p))
            assert(action == Action::None);
          confirms += action == Action::Confirm;
          retake += action == Action::Retake;
          cancel += action == Action::Cancel;
          library += action == Action::Library;
          const auto pixel = artwork(p, size, view, frame, image, false);
          if (image.contains(p) && state != Screen::Status) {
            const int x = (p.x - image.x) * frame.width / image.width;
            const int y = (p.y - image.y) * frame.height / image.height;
            assert(pixel == pixels[y * frame.stride + x]);
          }
        }
      }
      assert((confirms > 0) == (state == Screen::Review));
      assert((retake > 0) == (state == Screen::Review));
      assert((cancel > 0) == (state == Screen::Sending));
      assert((library > 0) == (state == Screen::Preview));
      for (int y = 0; y < size.height; y++)
        for (int x = 0; x < size.width; x++) {
          Point pt{x, y};
          char c = hit(size, state, pt);
          if (state == Screen::Preview && c == 'o') {
            auto b = button(size, state, Action::Snap);
            int u = 2 * (x - b.x) - 65, v = 2 * (y - b.y) - 65;
            assert(u * u + v * v <= 66 * 66);
          }
          if (c)
            assert(controls(pt, size, view) != Rail);
          if (image.contains(pt))
            assert(!c);
        }
    }
  }
  std::puts("PASS: LCD147 image integrity, answer bounds and touch actions in all rotations");
}
