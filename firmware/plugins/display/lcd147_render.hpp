// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "lcd147.hpp"
#include "status_font.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>

namespace board::lcd147::render {
struct View {
  int rotation;
  lcd147::Screen screen;
  std::array<char, 10> agent{};
  std::array<char, 21> title{};
  bool wifi, usb_host, sample;
  std::array<int, 13> bars{};
  uint16_t wave_color = 0;
  unsigned fade = 6;
  std::array<char, 6> countdown{};

  bool operator==(const View &other) const {
    return rotation == other.rotation && screen == other.screen &&
           agent == other.agent && title == other.title && wifi == other.wifi &&
           usb_host == other.usb_host && sample == other.sample &&
           bars == other.bars && wave_color == other.wave_color &&
           countdown == other.countdown && fade == other.fade;
  }
};
constexpr uint16_t Background = 0x0842, Rail = 0x10C4, White = 0xF7DF;
constexpr uint16_t Accent = 0x6657, Muted = 0x6B6E, Key = 0x29C8;

inline std::array<char, 10> name(std::string_view text) {
  std::array<char, 10> label{};
  const size_t limit = 6;
  size_t size = 0;
  for (unsigned char c : text) {
    if (c >= 'a' && c <= 'z')
      c -= 'a' - 'A';
    if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
        (size && (c == ' ' || c == '-'))) {
      if (size == limit) {
        label[size - 1] = '.';
        break;
      }
      label[size++] = c;
    }
  }
  if (!size)
    std::memcpy(label.data(), "PIKOO", 5);
  return label;
}

inline bool text_at(lcd147::Point p, std::string_view text, int x, int y,
             int scale = 1) {
  const int dx = p.x - x, dy = p.y - y;
  if (dx < 0 || dy < 0 || dx >= int(text.size()) * 6 * scale || dy >= 7 * scale)
    return false;
  const int col = dx / scale % 6, row = dy / scale;
  if (col == 5)
    return false;
  const char c = text[dx / (6 * scale)];
  if (c == '-')
    return row == 3;
  if (c == '.')
    return row == 6 && col % 2 == 0;
  static constexpr uint8_t digits[10][5] = {
      {0x3e,0x51,0x49,0x45,0x3e},{0,0x42,0x7f,0x40,0},
      {0x62,0x51,0x49,0x49,0x46},{0x22,0x41,0x49,0x49,0x36},
      {0x18,0x14,0x12,0x7f,0x10},{0x2f,0x49,0x49,0x49,0x31},
      {0x3e,0x49,0x49,0x49,0x32},{1,0x71,9,5,3},
      {0x36,0x49,0x49,0x49,0x36},{0x26,0x49,0x49,0x49,0x3e}};
  const auto *columns = c >= '0' && c <= '9' ? digits[c - '0'] : glyph(c);
  return columns[col] & (1 << row);
}

inline uint16_t sample_pixel(lcd147::Point point, lcd147::Rect area) {
  const int dx = point.x - area.x - area.width / 2;
  const int dy = point.y - area.y - area.height / 2;
  const int radius = area.height / 3;
  if (dx * dx + dy * dy <= radius * radius)
    return 0xffe0;
  return dy < 0 ? (dx < 0 ? 0x07ff : 0x001f) : (dx < 0 ? 0xf800 : 0x07e0);
}

inline uint16_t header(Point p, Panel size, const View &view) {
  const bool wide = size.width > size.height;
  const int center = wide ? content(size).width + 46 : 44;
  const std::string_view agent(view.agent.data());
  if (text_at(p, agent, center + 1 - int(agent.size()) * 6, wide ? 6 : 17, 2))
    return White;
  const int mid = wide ? center : 131, y0 = wide ? 34 : 24;
  const int signal = mid - (view.usb_host ? 24 : 8);
  for (int i = 0; i < 3; ++i) {
    const int height = 6 + i * 5;
    if (Rect{signal + 6*i, y0 + 8 - height, 4, height}.contains(p))
      return view.wifi ? Accent : Muted;
  }
  if (view.usb_host) {
    static constexpr std::string_view usb_symbol[]{
        "........#........",
        ".......###.......",
        "......#####......",
        "........#........",
        "...#....#....###.",
        "..###...#....###.",
        "...#....#....###.",
        "...#....#.....#..",
        "...#....#....#...",
        "...##...#...#....",
        "....##..#.##.....",
        ".....#####.......",
        "........#........",
        ".......###.......",
        "......#####......",
        "......#####......",
        ".......###.......",
    };

    const int x = p.x - mid - 8, y = p.y - y0 + 8;
    if (y >= 0 && y < 17 && x >= 0 && x < 17 && usb_symbol[y][x] == '#')
      return White;
  }
  return Rail;
}

inline uint16_t fade(uint16_t color, unsigned step) {
  return (((color >> 11) * step / 6) << 11) |
         ((((color >> 5) & 63) * step / 6) << 5) |
         ((color & 31) * step / 6);
}

inline uint16_t key_pixel(Point p, Rect box, Action action, const View &view) {
  const int x = p.x - box.x - box.width/2, y = p.y - box.y - box.height/2;
  const int r = x*x + y*y;
  if (action == Action::Shutter) {
    if (r <= 22*22 || (r >= 25*25 && r <= 28*28))
      return White;
    return Rail;
  }
  if (action == Action::Send) {
    const int edge = std::max(0, std::abs(x) - (box.width/2 - 25));
    if (edge*edge + y*y > 22*22)
      return Rail;
    const int dx = x;
    const bool tick = (dx >= -8 && dx <= -2 && std::abs(y - dx - 7) <= 2) ||
                      (dx >= -2 && dx <= 8 && std::abs(y + dx - 3) <= 2);
    if (tick)
      return Background;
    return view.fade < 6 ? Key : 0x4EB2;
  }
  if (r > 19*19)
    return Rail;
  if (action == Action::Cancel)
    return std::abs(std::abs(x) - std::abs(y)) <= 1 &&
           std::max(std::abs(x), std::abs(y)) <= 7 ? White : Key;
  const bool arrow = (r >= 49 && r <= 94 && (x >= 0 || y >= 0)) ||
                     (x >= -8 && x <= -1 && std::abs(y + 8) <= x + 8);
  return arrow ? fade(White, view.fade) : Key;
}

// The two small legends identify the physical keys, without touch targets.
inline uint16_t legend(Point p, int center) {
  const bool mic = p.y >= 107;
  const int x = p.x - center - 17, y = p.y - (mic ? 135 : 79);
  if (text_at({x,y}, mic ? "K2" : "K1", -45, -7, 2))
    return White;
  if (mic) {
    const int dy = std::max(std::abs(y + 3) - 4, 0);
    const int radius = x*x + y*y;
    if (x*x + dy*dy <= 16 || (y >= 0 && radius >= 49 && radius <= 81) ||
        (y >= 7 && y <= 12 && std::abs(x) <= 1) ||
        (y == 12 && std::abs(x) <= 5))
      return Accent;
  } else {
    const int r = x*x + y*y;
    if ((std::abs(x) <= 11 && std::abs(y) <= 8 &&
         (std::abs(x) >= 10 || std::abs(y) >= 7)) ||
        (std::abs(x) <= 5 && y >= -10 && y <= -8) || (r >= 10 && r <= 25))
      return White;
  }
  return Rail;
}

inline uint16_t controls(Point p, Panel size, const View &view) {
  if (p.y < 48)
    return header(p, size, view);
  const bool wide = size.width > size.height;
  const int center = wide ? content(size).width + 46 : size.width/2;
  if (view.screen == Screen::Status || view.screen == Screen::Answer)
    return wide ? legend(p, center) : Rail;
  const auto action = touch_action(size, view.screen, p);
  if (action != Action::None)
    return key_pixel(p, button(size, view.screen, action), action, view);
  if (view.screen == Screen::Sending) {
    const int y = wide ? 116 : 266;
    for (int dx : {-12, 0, 12}) {
      const int x = p.x - center - dx;
      if (x*x + (p.y-y)*(p.y-y) <= 12)
        return 0xBCDF;
    }
    if (text_at(p, "ANALYZING", center - 26, y + 18))
      return White;
  }
  if (view.screen == Screen::Review && !view.title[0] && view.countdown[0]) {
    const std::string_view time(view.countdown.data());
    const int y = p.y - (wide ? 155 : 305);
    const int x = p.x - center + int(time.size())*6 + 3;
    const int r = x*x + y*y;
    if ((r >= 26 && r <= 43) || (!x && y >= -3 && y <= 0) ||
        (y == 0 && x >= 0 && x <= 3) ||
        text_at(p, time, center + 11 - int(time.size())*6, (wide ? 155 : 305) - 7, 2))
      return White;
  }
  if (view.screen == Screen::Review && view.title[0]) {
    std::string_view message(view.title.data());
    if (message == "VISION UNAVAILABLE")
      message = "NO VISION";
    if (message == "CHECK VISION AUTH")
      message = "CHECK AUTH";
    if (text_at(p, message, center + 1 - int(message.size())*3, wide ? 155 : 300))
      return 0xFD68;
  }
  return Rail;
}

inline uint16_t artwork(Point p, Panel size, const View &view, Frame frame,
                        Rect image, bool sample) {
  const auto area = content(size);
  if (!area.contains(p))
    return controls(p, size, view);
  if (view.screen == Screen::Status) {
    const std::string_view title(view.title.data());
    const int scale = int(title.size())*12 <= area.width - 8 ? 2 : 1;
    const int left = (area.width - int(title.size())*6*scale)/2;
    int center = area.y + area.height/2;
    if (view.wave_color) {
      const int dx = p.x - area.width/2 + 63;
      if (dx >= 0 && dx < 130) {
        const int x = dx % 10 - 3;
        const int y = std::max(0, std::abs(p.y - center + 10) - view.bars[dx/10]);
        if (x*x + y*y <= 9)
          return view.wave_color;
      }
      center += 44;
    }
    return text_at(p, title, left, center - 4*scale, scale) ? White : Background;
  }
  if (!image.contains(p))
    return Background;
  if (sample)
    return sample_pixel(p, image);
  if (!frame)
    return Background;
  const int sx = (p.x - image.x) * frame.width / image.width;
  const int sy = (p.y - image.y) * frame.height / image.height;
  return frame.pixels[size_t(sy) * frame.stride + sx];
}
} // namespace board::lcd147::render
