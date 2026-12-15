// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string_view>

namespace board::lcd147 {
// Six RGB565 rows use at most 3,840 bytes of DMA-capable RAM at 320 px.
constexpr int TransferRows = 6;
enum class Screen { Status, Preview, Review, Sending, Answer, Library };

// The producer owns this native-endian RGB565 buffer until draw() returns.
struct Frame {
  const uint16_t *pixels = nullptr;
  uint16_t width = 0, height = 0, stride = 0;
  constexpr explicit operator bool() const {
    return pixels && width && height && stride >= width;
  }
};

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
  bool save_ready = false;
  std::string_view buttons{};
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
  const int x = 171 - raw_x, y = raw_y;
  switch (angle) {
  case 90:  return Point{319 - y, x};
  case 180: return Point{171 - x, 319 - y};
  case 270: return Point{y, 171 - x};
  default:  return Point{x, y};
  }
}

enum class Action { None, Library, Retake, Cancel, Save };

// Drawing and hit testing share these rectangles in logical panel coordinates.
constexpr Rect button(Panel size, Screen screen, Action action) {
  const bool wide = size.width > size.height;
  const int left = content(size).width;
  const bool review = screen == Screen::Review;
  const bool answer = screen == Screen::Answer;
  const bool preview = screen == Screen::Preview;
  if (action == Action::Cancel && (preview || review || answer || screen == Screen::Sending))
    return wide ? Rect{left + (review ? 1 : 24), 49, 44, 44}
                : Rect{2, 243, 40, 48};
  if ((preview && action == Action::Library) || (answer && action == Action::Retake))
    return wide ? Rect{left + 24, 95, 44, 44} : Rect{45, 243, 40, 48};
  if (review && action == Action::Retake)
    return wide ? Rect{left + 47, 49, 44, 44} : Rect{45, 243, 40, 48};
  if (review && action == Action::Save)
    return wide ? Rect{left + 1, 96, 44, 48} : Rect{88, 243, 40, 48};
  return {};
}

constexpr Action touch_action(Panel size, Screen screen, Point point) {
  if (content(size).contains(point))
    return Action::None;
  for (auto action : {Action::Cancel, Action::Retake, Action::Library, Action::Save})
    if (button(size, screen, action).contains(point))
      return action;
  return Action::None;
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
void isolate_display();
uint32_t backlight_errors();
void suspend(bool sleeping);
} // namespace board::lcd147
