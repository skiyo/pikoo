// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace board::lcd147 {
enum class Screen { Status, Preview, Review, Sending, Answer };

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
  unsigned remaining = 0, fade = 6;
  float level = 0;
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

constexpr Rect viewport(Panel size) {
  return size.width > size.height ? Rect{48, 2, 224, 168}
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

enum class Action { None, Retake, Send, Cancel };
constexpr Rect review_button(Panel size, Action action) {
  if (action == Action::Cancel)
    return {0, 0, 48, 48};
  return {action == Action::Retake ? 0 : size.width - 48,
          size.height - 52, 48, 52};
}
constexpr Action review_action(Panel size, Point point) {
  if (review_button(size, Action::Retake).contains(point))
    return Action::Retake;
  if (review_button(size, Action::Send).contains(point))
    return Action::Send;
  return review_button(size, Action::Cancel).contains(point)
             ? Action::Cancel : Action::None;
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
void show_demo(Screen mode);
Screen demo();
int rotation();
bool screen_visible();
void suspend(bool sleeping);
} // namespace board::lcd147
