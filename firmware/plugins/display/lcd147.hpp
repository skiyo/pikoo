// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string_view>

namespace board::lcd147 {
// One bounded internal DMA buffer. Larger bursts reduce the number of
// times the display task must be rescheduled during a Live conversation.
constexpr int TransferRows = 12;
enum class Screen {
  Status,
  Preview,
  Review,
  Sending,
  Answer,
  Library,
  Grid,
  Picture,
  Delete,
  Confirm,
  Calibrate,
  WifiSetup
};
enum class Mark : uint8_t { None, Busy, Good, Failed };
enum class Transfer : uint8_t { Connecting, Uploading, Recognizing };
struct Overlay {
  char pressed = 0;
  uint8_t tiles = 0, stars = 0, target = 0;
  Mark stored = Mark::None, remembered = Mark::None;
  bool talking = false;
  Transfer transfer = Transfer::Connecting;
  uint8_t percent = 0;
  bool operator==(const Overlay &o) const {
    return pressed == o.pressed && tiles == o.tiles && stars == o.stars &&
           target == o.target && stored == o.stored &&
           remembered == o.remembered && talking == o.talking &&
           transfer == o.transfer && percent == o.percent;
  }
};

// Borrowed only during draw(). The panel's DMA consumes a private SRAM strip.
// Native-endian RGB565 unless the camera already supplied panel byte order.
struct Frame {
  const uint16_t *pixels = nullptr;
  uint16_t width = 0, height = 0, stride = 0;
  bool wire_order = false;
  constexpr explicit operator bool() const {
    return pixels && width && height && stride >= width;
  }
};

struct SetupCode;
struct Scene {
  std::string_view agent;
  const char *status;
  bool wifi;
  bool usb_host = false;
  Screen screen = Screen::Status;
  Frame frame{};
  uint64_t frame_id = 0;
  std::string_view answer{};
  unsigned fade = 6;
  bool microphone = false;
  float level = 0;
  std::string_view buttons{};
  Overlay ui{};
  Frame tiles[4]{};
  const SetupCode *setup_code = nullptr;
  void (*strip_done)() = nullptr; // Graphics task, after DMA releases the buffer.
};

struct Panel {
  int width, height, x_offset, y_offset;
  uint8_t madctl;
};

constexpr Panel panel(int angle) {
  switch (angle) {
  case 90:  return {320, 172, 0, 34, 0x60};
  case 180: return {172, 320, 34, 0, 0xc0};
  case 270: return {320, 172, 0, 34, 0xa0};
  default:  return {172, 320, 34, 0, 0x00};
  }
}

struct Point { int x, y; };
struct Rect {
  int x, y, width, height;
  constexpr bool contains(Point point) const {
    return point.x >= x && point.x < x + width &&
           point.y >= y && point.y < y + height;
  }
};

// Keep the complete 224x168 image. Nothing interactive lives in content().
constexpr Rect content(Panel size) {
  return size.width > size.height ? Rect{0, 0, 228, size.height}
                                  : Rect{0, 48, size.width, 188};
}
constexpr Rect viewport(Panel size) {
  return size.width > size.height ? Rect{2, 2, 224, 168}
                                  : Rect{2, 97, 168, 126};
}

constexpr std::optional<Point> map_touch(int angle, uint16_t raw_x,
                                          uint16_t raw_y) {
  if (raw_x >= 172 || raw_y >= 320)
    return std::nullopt;
  // SKU 30499: in the default landscape orientation AXS5106L X runs
  // down the panel and Y runs to the right. Rotate from that physical frame.
  switch (angle) {
  case 90:  return Point{raw_y, raw_x};
  case 180: return Point{171 - raw_x, raw_y};
  case 270: return Point{319 - raw_y, 171 - raw_x};
  default:  return Point{raw_x, 319 - raw_y};
  }
}

// Controls use their actual visible outline, including the round shutter.
// Confirm belongs only to a fully rendered review. It shares the K3 send gate.
enum class Action : char {
  None = 0,
  Library = 'a',
  Retake = 'r',
  Cancel = 'x',
  Confirm = 'y',
  Snap = 'o',
  Continue = 'c'
};
constexpr bool landscape(Panel p) { return p.width > p.height; }
constexpr Rect button(Panel p, Screen s, Action a) {
  const bool w = landscape(p);
  switch (s) {
  case Screen::Preview:
    if (a == Action::Snap)
      return w ? Rect{241, 31, 66, 66} : Rect{12, 243, 66, 66};
#if !PIKOO_LIVE_VIDEO
    if (a == Action::Library)
      return w ? Rect{241, 110, 66, 50} : Rect{94, 251, 66, 50};
#endif
    break;
  case Screen::Review:
    if (a == Action::Confirm)
      return w ? Rect{241, 30, 66, 52} : Rect{12, 239, 66, 52};
    if (a == Action::Retake)
      return w ? Rect{241, 91, 66, 52} : Rect{94, 239, 66, 52};
    break;
  case Screen::Sending:
    if (a == Action::Cancel)
      return w ? Rect{241, 109, 66, 50} : Rect{94, 250, 66, 50};
    break;
  case Screen::Answer:
#if PIKOO_LIVE_VIDEO
    if (a == Action::Retake)
      return w ? Rect{241, 62, 66, 44} : Rect{12, 248, 66, 44};
    if (a == Action::Continue)
      return w ? Rect{241, 112, 66, 44} : Rect{94, 248, 66, 44};
#else
    if (a == Action::Continue)
      return w ? Rect{241, 113, 66, 50} : Rect{94, 250, 66, 50};
#endif
    break;
  default:
    break;
  }
  return {};
}
constexpr bool inside(Rect r, Point p, bool circle = false) {
  if (!r.contains(p))
    return false;
  // Half-pixel centres keep even-sized shapes symmetric.
  int radius = circle ? r.width : 30;
  int dx = 2 * (p.x - r.x) + 1 - r.width, dy = 2 * (p.y - r.y) + 1 - r.height;
  dx = (dx < 0 ? -dx : dx) - r.width + radius;
  dy = (dy < 0 ? -dy : dy) - r.height + radius;
  return dx <= 0 || dy <= 0 || dx * dx + dy * dy <= radius * radius;
}
constexpr Action touch_action(Panel p, Screen s, Point pt) {
  if (content(p).contains(pt))
    return Action::None;
  for (auto a : {Action::Snap, Action::Library, Action::Retake, Action::Confirm,
                 Action::Cancel, Action::Continue})
    if (inside(button(p, s, a), pt, a == Action::Snap))
      return a;
  return Action::None;
}
constexpr Rect tile(Panel p, int i) {
  return landscape(p) ? Rect{3 + 112 * (i % 2), 3 + 84 * (i / 2), 108, 81}
                      : Rect{4 + 84 * (i % 2), 60 + 64 * (i / 2), 80, 60};
}
constexpr Rect shelf_key(Panel p, Screen page, int i, int n) {
  if (i < 0 || i >= n || !n)
    return {};
  if (page == Screen::Library) {
    int cols = landscape(p) ? n : (n > 3 ? 3 : n);
    int w = p.width / cols;
    return {(i % cols) * w + (w - 44) / 2,
            p.height - 45 - 46 * ((n - 1) / cols - i / cols), 44, 44};
  }
  if (!landscape(p))
    return {9 + (i % 2) * 82, 225 + 48 * (i / 2), 72, 46};
  if ((page == Screen::Grid || page == Screen::Delete) && i >= 2)
    return {229 + (i - 2) * 46, 123, 44, 44};
  if (page == Screen::Confirm)
    return {241, 68 + 53 * i, 66, 46};
  return {237, 28 + 47 * i, 74, 44};
}
constexpr char hit(Panel p, Screen page, Point pt,
                   std::string_view buttons = {}, uint8_t tiles = 0) {
  if (page == Screen::Grid)
    for (int i = 0; i < 4; i++)
      if ((tiles & (1 << i)) && tile(p, i).contains(pt))
        return char('1' + i);
  for (int i = 0; i < int(buttons.size()); ++i)
    if (buttons[i] != ' ' &&
        inside(shelf_key(p, page, i, int(buttons.size())), pt))
      return buttons[i];
  return char(touch_action(p, page, pt));
}
constexpr Point calibration_point(Panel p, int i) {
  return i == 4
             ? Point{p.width / 2, p.height / 2}
             : Point{(i & 1) ? p.width - 21 : 20, (i & 2) ? p.height - 21 : 20};
}
// Report orientation candidates without mutating the user's mounting profile.
struct Calibration {
  Point raw[5]{};
  int candidate(int degrees) const {
    for (int variant = 0; variant < 4; ++variant) {
      bool ok = true;
      for (int i = 0; i < 5; i++) {
        auto p = map_touch(degrees, raw[i].x, raw[i].y);
        if (!p) {
          ok = false;
          break;
        }
        auto size = panel(degrees);
        if (variant & 1)
          p->x = size.width - 1 - p->x;
        if (variant & 2)
          p->y = size.height - 1 - p->y;
        auto t = calibration_point(size, i);
        int dx = p->x - t.x, dy = p->y - t.y;
        // A finger can cover a corner target. This tolerance only diagnoses
        // orientation and never increases a control's actual touch area.
        constexpr int radius = 22;
        if (dx * dx + dy * dy > radius * radius)
          ok = false;
      }
      if (ok)
        return variant;
    }
    return -1;
  }
};
// The touch controller shares I2C with the OV5640. Only count real failed
// transactions. A deferred poll must never be interpreted as a finger-up.
struct TouchBackoff {
  uint64_t next = 0, next_idle = 0;
  unsigned misses = 0;
  // Only slow down after a verified UP. A contact, a physical key edge
  // (including K3 release) or a disarmed gesture needs fresh evidence.
  bool skip_idle(uint64_t at, bool urgent) const {
    return !urgent && !misses && at < next_idle;
  }
  void released(uint64_t at) { next_idle = at + 16; }
  bool due(uint64_t at) const { return at >= next; }
  void clear() { *this = {}; }
  bool failed(uint64_t at) {
    if (!due(at))
      return false;
    next = at + (misses ? (100u << (misses < 4 ? misses : 4)) : 20u);
    if (misses < 6)
      ++misses;
    return misses == 6;
  }
};
struct Gesture {
  uint64_t page = 0;
  Point start{}, last{};
  bool locked = true, down = false, can_swipe = false;
  char pressed = 0;
  void cancel() { *this = Gesture{}; }
  // No position is supplied by the controller on UP. Check the last sampled
  // contact, and never interpret a missing sample as a release.
  char update(bool contact, Point pos, char key, uint64_t token, bool swipe) {
    if (locked || !token || (down && token != page)) {
      cancel();
      locked = contact;
      return 0;
    }
    if (!contact) {
      char result = 0;
      if (down) {
        result = pressed;
        int dx = last.x - start.x, dy = last.y - start.y;
        if (swipe && can_swipe && (dx >= 38 || dx <= -38) && dy > -25 &&
            dy < 25)
          result = dx < 0 ? '>' : '<';
      }
      down = false;
      pressed = 0;
      return result;
    }
    if (!down) {
      page = token;
      start = pos;
      down = true;
      pressed = key;
      can_swipe = swipe && (!key || (key >= '1' && key <= '4'));
    } else if (key != pressed)
      pressed = 0;
    last = pos;
    return 0;
  }
};
// A release cannot validate a press that woke the panel, overlapped a
// touch, or crossed an error. Only a new physical DOWN re-arms this latch.
struct ShutterLatch {
  bool blocked = true;
  void press(bool lit) { blocked = !lit; }
  void reject() { blocked = true; }
  bool release() {
    const bool valid = !blocked;
    blocked = true;
    return valid;
  }
};
constexpr int DimAfter = 30000;
constexpr int dimmed(int percent) {
  return percent > 0 ? (percent < 5 ? 1 : percent / 5) : 0;
}

constexpr Rect fit(Rect window, Frame frame) {
  if (!frame)
    return window;
  const int scaled_width = window.height * frame.width / frame.height;
  if (scaled_width <= window.width) {
    const int width = scaled_width > 0 ? scaled_width : 1;
    return {window.x + (window.width - width) / 2, window.y,
            width, window.height};
  }
  const int scaled_height = window.width * frame.height / frame.width;
  const int height = scaled_height > 0 ? scaled_height : 1;
  return {window.x, window.y + (window.height - height) / 2,
          window.width, height};
}

bool draw(const Scene &scene);
bool transfer_healthy();
void show_demo(Screen mode);
Screen demo();
int rotation();
bool screen_visible();
void prepare_standby();
bool panel_asleep();
bool backlight_held_low();
bool backlight_signal_high();
bool recover_panel();
void isolate_display();
uint32_t backlight_errors();
void suspend(bool sleeping);
void dim(bool reduced);
} // namespace board::lcd147
