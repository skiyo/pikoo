// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "lcd147.hpp"
#include "status_font.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace board::lcd147::render {
struct View {
  int rotation;
  lcd147::Screen screen;
  std::array<char, 10> agent{};
  std::array<char, 21> title{};
  bool wifi, usb_host, sample;
  std::array<uint8_t, 17> bars{};
  std::array<uint16_t, 17> colors{};
  bool animated() const { return colors[0] != 0; }
  unsigned fade = 6;
  std::array<char, 6> countdown{};

  bool save_ready = false;
  std::array<char, 7> buttons{};
  bool same_layout(const View &other) const {
    return buttons == other.buttons && save_ready == other.save_ready &&
           rotation == other.rotation && screen == other.screen &&
           agent == other.agent && title == other.title && wifi == other.wifi &&
           usb_host == other.usb_host && sample == other.sample &&
           countdown == other.countdown && fade == other.fade;
  }
  bool operator==(const View &other) const {
    return same_layout(other) && colors == other.colors && bars == other.bars;
  }
};
// Only consecutive, identical QVGA preview layouts can reuse the controls.
// Any transition, including a sample, review or recovery, needs a full draw.
inline bool qvga_preview(const View &view, Frame frame, uint64_t id) {
  return view.screen == Screen::Preview && !view.sample && frame && id &&
         frame.width == 320 && frame.height == 240;
}

template<int Width> constexpr auto preview_columns() {
  std::array<uint16_t, Width> indices{};
  for (int x = 0; x < Width; ++x) indices[x] = x * 320 / Width;
  return indices;
}

// Same nearest-neighbour mapping and RGB565 wire order as artwork(), with
// no UI hit testing or integer division in the pixel loop.
inline void preview_rows(uint16_t *out, Frame frame, Panel size, int y, int count) {
  static constexpr auto wide = preview_columns<viewport(panel(90)).width>();
  static constexpr auto tall = preview_columns<viewport(panel(0)).width>();
  const auto area = viewport(size);
  const auto *columns = size.width > size.height ? wide.data() : tall.data();
  for (int j = 0; j < count; ++j) {
    const int sy = (y + j - area.y) * frame.height / area.height;
    const auto *row = frame.pixels + size_t(sy) * frame.stride;
    for (int x = 0; x < area.width; ++x)
      *out++ = __builtin_bswap16(row[columns[x]]);
  }
}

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
  return view.screen == Screen::Status || view.screen == Screen::Answer ? Background : Rail;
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
  if (action == Action::Save) {
    if (r > 19 * 19)
      return Rail;
    bool icon = (std::abs(x) <= 1 && y >= -9 && y <= 4) ||
                (std::abs(y + std::abs(x) - 4) <= 1 && std::abs(x) <= 6) ||
                (y >= 8 && y <= 9 && std::abs(x) <= 8);
    return icon ? (view.save_ready && view.fade == 6 ? White : Muted) : Key;
  }
  if (action == Action::Send) {
    const int edge = std::max(0, std::abs(x) - std::max(0, box.width / 2 - 22));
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

// Compute motion once per frame, never inside the panel's pixel loop.
inline uint16_t blend(uint16_t a, uint16_t b, int weight) {
  const int inv = 32 - weight;
  const auto rb = ((a & 0xf81f) * inv + (b & 0xf81f) * weight) >> 5;
  const auto g = ((a & 0x07e0) * inv + (b & 0x07e0) * weight) >> 5;
  return (rb & 0xf81f) | (g & 0x07e0);
}

constexpr int WaveRadius = 40;
struct VoiceWave {
  float envelope = 0;
  int64_t last_us = 0;

  void update(View &view, float level, int64_t us) {
    const std::string_view title(view.title.data());
    const bool talking = title == "SPEAKING";
    const bool thinking = title == "THINKING";
    const bool connecting = title == "CONNECTING";
    if (view.screen != Screen::Status ||
        !(talking || thinking || connecting || title == "LISTENING")) {
      envelope = 0;
      last_us = 0;
      return;
    }
    const float dt = last_us ? std::clamp((us - last_us) * 1e-6f, 0.f, .25f) : .05f;
    last_us = us;
    const float target = (thinking || connecting) ? 0.f : std::clamp(level, 0.f, 1.f);
    // A quick attack follows syllables. A slower release bridges pauses.
    envelope += (target - envelope) * (1.f - std::exp(-dt / (target > envelope ? .055f : .23f)));
    const float phase = (us % 12000000) * (6.2831853f / 12000000.f);
    const uint16_t left = thinking ? 0x923F : talking ? 0x327F : connecting ? 0x3BDE : 0x2691;
    const uint16_t right = thinking ? 0xFB97 : talking ? 0x46FA : connecting ? 0x963F : 0x265F;
    for (int i = 0; i < 17; ++i) {
      const int offset = i - 8;
      const float taper = 1.f - std::abs(offset) / 8.f;
      float height;
      if (thinking || connecting) {
        const float travel = .5f + .5f * std::cos(phase * (thinking ? 7 : 5) - offset * .54f);
        height = (3.f + 18.f * travel * travel) * taper;
      } else {
        const float ripple = .55f + .26f * std::sin(phase * (talking ? 16 : 8) - offset * .85f)
                                + .19f * std::cos(phase * 5 + offset * 1.63f);
        height = (3.f + (11.f + 21.f * envelope) * ripple) * taper;
      }
      view.bars[i] = uint8_t(height + .5f);
      const auto color = blend(left, right, i * 2);
      view.colors[i] = blend(color, White, int(taper * 9));
    }
  }
};

inline uint16_t wave_pixel(Point p, Panel size, const View &view) {
  const int u = p.x - size.width / 2 + 85;
  const int v = std::abs(p.y - size.height / 2);
  if (u < 0 || u >= 170 || v >= WaveRadius)
    return Background;
  const int i = u / 10, x = u % 10 - 5;
  const int y = std::max(0, v - view.bars[i]);
  const int d = x*x + y*y;
  if (d > 25)
    return Background;
  const auto color = view.colors[i];
  if (d <= 9)
    return color;
  return blend(Background, color, d < 16 ? 2 * (17 - d) : 2);
}

inline uint16_t controls(Point p, Panel size, const View &view) {
  if (p.y < 48)
    return header(p, size, view);
  const bool wide = size.width > size.height;
  const int center = wide ? content(size).width + 46 : size.width/2;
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
  if (view.screen == Screen::Library) {
    int n = int(std::strlen(view.buttons.data()));
    if (n && p.y >= size.height - 46) {
      int i = p.x * n / size.width;
      int x = p.x - (2 * i + 1) * size.width / (2 * n),
          y = p.y - size.height + 23;
      int u = std::abs(x), v = std::abs(y);
      bool ink = false;
      char c = view.buttons[i];
      switch (c) {
      case '1':
      case '2':
      case '3':
      case '4':
      case '5': {
        ink = text_at({x, y}, std::string_view(&c, 1), -7, -10, 3);
        break;
      }
      case 'x':
        ink = u <= 8 && std::abs(u - v) <= 1;
        break;
      case '<':
      case '>':
        ink = v <= 9 && std::abs((c == '<' ? x : -x) - v + 5) <= 1;
        break;
      case 'r':
        ink = x >= -6 && 2 * v <= 12 - x;
        break;
      case 'd':
        ink = (v <= 8 && u >= 6 && u <= 7) || (u <= 6 && y == 8) ||
              (u <= 9 && y == -10) || (u <= 3 && y == -12);
        break;
      case 'a':
        ink = (u == 10 && v <= 8) || (v == 8 && u <= 10) ||
              (u <= 9 && y == std::abs(x + 2) - 5) ||
              ((x - 5) * (x - 5) + (y + 4) * (y + 4) <= 4);
        break;
      case 'w':
        ink = (u == 8 && v <= 10) || (v == 10 && u <= 8) ||
              (u <= 5 && v <= 6 && v % 4 == 0);
        break;
      case 'y':
        ink = (x >= -8 && x <= -2 && std::abs(y - x - 7) <= 1) ||
              (x >= -2 && x <= 8 && std::abs(y + x - 3) <= 1);
        break;
      }
      return ink ? (c == 'd' ? 0xfac9 : White)
                 : (u < 17 && v < 17 ? Key : Rail);
    }
    if (!frame || !image.contains(p))
      return Background;
    return frame.pixels[size_t((p.y - image.y) * frame.height / image.height) *
                            frame.stride +
                        (p.x - image.x) * frame.width / image.width];
  }
  if (view.screen == Screen::Status || view.screen == Screen::Answer) {
    if (p.y < 48 && (size.width <= size.height || p.x >= content(size).width))
      return header(p, size, view);
    if (view.screen == Screen::Answer)
      return Background;
    const int center = size.height / 2;
    if (view.animated() && std::abs(p.y - center) < WaveRadius)
      return wave_pixel(p, size, view);
    const std::string_view title(view.title.data());
    const int scale = int(title.size()) * 12 <= size.width - 8 ? 2 : 1;
    const int left = (size.width - int(title.size()) * 6 * scale) / 2;
    const int cy = center + (view.animated() ? 55 : 0);
    return text_at(p, title, left, cy - 4 * scale, scale)
               ? (view.animated() ? 0xB638 : White) : Background;
  }
  if (!content(size).contains(p))
    return controls(p, size, view);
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
