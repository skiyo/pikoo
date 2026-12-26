// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "lcd147.hpp"
#include "status_font.hpp"
#include "setup_code.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace board::lcd147::render {
struct View {
  int rotation;
  lcd147::Screen screen;
  std::array<char, 14> agent{};
  std::array<char, 21> title{};
  bool wifi, usb_host, sample;
  std::array<uint8_t, 17> bars{};
  std::array<uint16_t, 17> colors{};
  bool animated() const { return colors[0] != 0; }
  unsigned fade = 6;
  bool microphone = false;

  std::array<char, 7> buttons{};
  Overlay ui{};
  uint8_t phase = 0;
  bool same_layout(const View &other) const {
    return ui == other.ui && buttons == other.buttons &&
           rotation == other.rotation &&
           screen == other.screen && agent == other.agent &&
           (title == other.title || (screen == Screen::Preview && !sample)) &&
           wifi == other.wifi &&
           usb_host == other.usb_host && sample == other.sample &&
           microphone == other.microphone && fade == other.fade;
  }
  bool operator==(const View &other) const {
    return phase == other.phase && same_layout(other) &&
           colors == other.colors && bars == other.bars;
  }
};
// Talking/listening labels have no pixels on the viewfinder. Changes to
// microphone, Wi-Fi and USB indicators still require a header update.
inline bool preview_header_only(const View &before, const View &after) {
  if (after.screen != Screen::Preview || after.sample || before == after ||
      !landscape(panel(after.rotation))) return false;
  View current = before;
  current.microphone = after.microphone;
  current.usb_host = after.usb_host;
  current.wifi = after.wifi;
  return current == after;
}
#if PIKOO_LIVE_VIDEO
// Feedback never overlays a landscape preview. Leave the fast contiguous
// image path intact on the first frame after a button or SD receipt.
constexpr Rect SnapshotBadge{252,36,44,44};
inline bool preview_badge_only(const View &before,const View &after) {
  if (after.screen!=Screen::Preview || after.sample ||
      !landscape(panel(after.rotation)) || before==after) return false;
  View shown=before;
  shown.ui.stored=after.ui.stored;
  shown.ui.connected=after.ui.connected;
  return shown==after;
}
#endif
// A single reviewed image remains unchanged through send, retry and
// answer. The landscape control rail is outside the image. Repaint the
// whole screen for samples, a new image, rotation or panel reinitialization.
inline bool photo_rail_only(const View &before, const View &after,
                            uint64_t previous_id, uint64_t id) {
  auto still = [](Screen page) {
    return page == Screen::Review || page == Screen::Sending || page == Screen::Answer;
  };
  return id && previous_id == id && !before.sample && !after.sample &&
         before.rotation == after.rotation && landscape(panel(after.rotation)) &&
         still(before.screen) && still(after.screen);
}

// Only consecutive, matching preview layouts can reuse the controls.
// Any transition, including a sample, review or recovery, needs a full draw.
inline bool qvga_preview(const View &view, Frame frame, uint64_t id) {
  return view.screen == Screen::Preview && !view.sample && frame && id &&
         ((frame.width == 320 && frame.height == 240) ||
          (frame.width == 224 && frame.height == 168));
}

template<int Width, int Source = 320> constexpr auto preview_columns() {
  std::array<uint16_t, Width> indices{};
  for (int x = 0; x < Width; ++x) indices[x] = x * Source / Width;
  return indices;
}

// Same nearest-neighbour mapping and RGB565 wire order as artwork(), with
// no UI hit testing or integer division in the pixel loop.
inline void preview_rows(uint16_t *out, Frame frame, Panel size, int y, int count) {
  static constexpr auto wide = preview_columns<viewport(panel(90)).width>();
  static constexpr auto tall = preview_columns<viewport(panel(0)).width>();
  const auto area = viewport(size);
  if (frame.wire_order && frame.width == area.width && frame.height == area.height &&
      frame.stride == frame.width) {
    // Avoid per-pixel work on the native OV5640 landscape path.
    std::memcpy(out, frame.pixels + size_t(y - area.y) * frame.stride,
                size_t(count) * frame.width * sizeof(*out));
    return;
  }
  static constexpr auto native_wide = preview_columns<viewport(panel(90)).width,224>();
  static constexpr auto native_tall = preview_columns<viewport(panel(0)).width,224>();
  const auto *columns = frame.width == 224
      ? (size.width > size.height ? native_wide.data() : native_tall.data())
      : (size.width > size.height ? wide.data() : tall.data());
  for (int j = 0; j < count; ++j) {
    const int sy = (y + j - area.y) * frame.height / area.height;
    const auto *row = frame.pixels + size_t(sy) * frame.stride;
    for (int x = 0; x < area.width; ++x) {
      auto pixel = row[columns[x]];
      *out++ = frame.wire_order ? pixel : __builtin_bswap16(pixel);
    }
  }
}

constexpr uint16_t Background = 0x08e3, Rail = 0x10E6, White = 0xffdf;
constexpr uint16_t Accent = 0x7f17, Muted = 0x6b6e, Key = 0x29eb;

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

constexpr uint16_t Gold = 0xfe6c, Coral = 0xfc0f, Blue = 0x559f;
// Fixed one-bit masks are generated by the compiler. All controls use the
// same primitive on the panel and in the pixel-level host fixture.
constexpr int mag(int x) { return x < 0 ? -x : x; }
constexpr bool stroke(char c, int x, int y) {
  int u = mag(x), v = mag(y), r = x * x + y * y;
  bool frame = u <= 11 && v <= 9 && (u >= 10 || v >= 8);
  bool star = u + v * 3 <= 10 || v + u * 3 <= 10 || u + v <= 5;
  bool trash = (v <= 8 && u >= 6 && u <= 7) || (u <= 6 && y == 8) ||
               (u <= 9 && y >= -11 && y <= -10) || (u <= 3 && y == -13) ||
               (v <= 4 && (u == 2 || u == 3));
  switch (c) {
  case 'f':
    return star || (x + y == 0 && u < 11);
  case '*':
    return star || ((x - 7) * (x - 7) + (y + 7) * (y + 7) <= 3);
  case 'd':
    return trash;
  case 'z':
    return trash || star;
  case 'm':
    return u >= 2 && u <= 10 && v >= 2 && v <= 10;
  case 'c':
    return (u <= 12 && v <= 8 && (u >= 11 || v >= 7)) ||
           (u <= 5 && y >= -11 && y < -7) || (r >= 10 && r <= 28);
  case 'a':
    return frame ||
           (x >= -9 && x <= 9 && mag(y - mag(x + 2) + 6) <= 1 && y < 7) ||
           ((x - 6) * (x - 6) + (y + 4) * (y + 4) <= 3) ||
           (y == 12 && x >= -13 && x <= 8) || (x == -14 && y >= -5 && y <= 11);
  case 'r':
    return (r >= 60 && r <= 105 && (x >= -6 || y >= 0)) ||
           (x >= -8 && x <= 0 &&
            (mag(y + 7) <= 1 || (x <= -6 && y >= -12 && y <= -6)));
  case 'x':
    return mag(u - v) <= 1 && u <= 8 && v <= 8;
  case 'y':
    return (x >= -10 && x <= -3 && mag(y - x - 9) <= 1) ||
           (x >= -3 && x <= 10 && mag(y + x - 3) <= 1);
  case '<':
  case '>':
    return v <= 9 && mag((c == '<' ? x : -x) - v + 5) <= 1;
  case 'w':
    return (u <= 9 && v <= 10 && (u >= 8 || v >= 9)) ||
           (u <= 5 && v <= 6 && v % 4 == 0);
  case 'p':
    return x >= -6 && v * 2 <= 13 - x;
  case 'i':
    return (u <= 11 && mag(v * 2 + u - 12) <= 2) || r <= 10;
  case 'M':
    return (u <= 3 && y >= -9 && y <= 2) || (u == 6 && y >= -3 && y <= 3) ||
           (u <= 5 && y == 4) || (u == 0 && y >= 4 && y <= 8) ||
           (u <= 4 && y == 8);
  case 'U':
    return (u == 0 && v <= 7) || (y <= -5 && y >= -8 && u <= y + 8) ||
           (x >= -5 && x <= 0 && y == x + 3) ||
           (x >= 0 && x <= 5 && y == 1 - x) ||
           (u >= 4 && u <= 6 && y >= -5 && y <= -3) ||
           (y >= 6 && y <= 8 && u <= 1);
  case 'W': {
    int d = x * x + (y - 5) * (y - 5);
    return d <= 3 ||
           (u <= 5 - y && ((d >= 22 && d <= 40) || (d >= 82 && d <= 120)));
  }
  case '!':
    return u <= 1 && ((y >= -9 && y <= 3) || (y >= 7 && y <= 9));
  case 'h':
    return y >= -10 && y <= 10 &&
           ((u <= 1 && y >= -9) || (u <= 6 && mag(y - u + 9) <= 1));
  default:
    return false;
  }
}
constexpr std::string_view symbols = "f*dzmcarxy<>wpiMUW!h";
constexpr auto make_masks() {
  std::array<std::array<uint32_t, 27>, symbols.size()> masks{};
  for (size_t i = 0; i < symbols.size(); i++)
    for (int y = -13; y <= 13; y++)
      for (int x = -13; x <= 13; x++)
        if (stroke(symbols[i], x, y))
          masks[i][y + 13] |= 1u << (x + 13);
  return masks;
}
inline bool mark(char key, int x, int y) {
  static constexpr auto masks = make_masks();
  if (mag(x) > 13 || mag(y) > 13)
    return false;
  auto i = symbols.find(key);
  return i < symbols.size() && (masks[i][y + 13] & (1u << (x + 13)));
}
inline uint16_t header(Point p, Panel size, const View &v) {
  int y = p.y - 14;
  if (mark('W', p.x - size.width + 52, y))
    return v.wifi ? White : Muted;
  if (v.usb_host && mark('U', p.x - size.width + 29, y))
    return White;
  if (v.microphone && mark('M', p.x - size.width + 78, y))
    return Coral;
  return v.screen == Screen::Status ? Background : Rail;
}
inline uint16_t key_pixel(Point p, Rect b, char key, const View &view) {
  int x = p.x - b.x - b.width / 2, y = p.y - b.y - b.height / 2;
  bool held = view.ui.pressed == key;
  if (key == 'm' && view.screen == Screen::Picture &&
      view.ui.remembered == Mark::Good && mark('*', x - 18, y - 8)) return Gold;
  const bool confirm = view.screen == Screen::Review && key == 'y';
  const bool primary = confirm || (key == 'c' && view.screen == Screen::Answer);
  const bool disabled = view.screen == Screen::Review && !view.fade;
  const bool destructive = key == 'd' || key == 'f' || key == 'z';
  const uint16_t bg = held && !disabled ? Blue : primary && !disabled ? Accent : Key;
  if (confirm) {
    // A bold check is the sole primary action, even without a storage card.
    const bool check = (x >= -14 && x <= -4 && mag(y - x - 12) <= 2) ||
                       (x >= -4 && x <= 14 && mag(y + x - 4) <= 2);
    return check ? (disabled ? Muted : held ? White : Background) : bg;
  }
  if (key == 'r' && view.screen == Screen::Library)
    key = 'p';
  if (key >= '1' && key <= '5')
    return text_at({x, y}, std::string_view(&key, 1), -7, -10, 3) ? White : bg;
  if (key == 'z') {
    if (mark('d', x + 9, y))
      return Coral;
    if (mark('*', x - 10, y))
      return Gold;
    return bg;
  }
  if (!mark(key, x, y))
    return bg;
  if (key == '!')
    return Coral;
  return disabled       ? Muted
         : destructive  ? Coral
         : bg == Accent ? Background
                        : White;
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
    // On a shared preview, talking denotes the static camera badge. Advancing
    // the phase there invalidates the image-only DMA path on every slow frame.
    const bool animate = view.screen == Screen::Sending ||
                         (view.ui.talking && view.screen != Screen::Preview);
    view.phase = animate ? (us / 120000) % 16 : 0;
    const std::string_view title(view.title.data());
    const bool talking = title == "SPEAKING";
    const bool thinking = title == "THINKING";
    const bool connecting = title == "CONNECTING";
    if (view.screen == Screen::Status &&
        (thinking || connecting || title == "CAMERA STARTING" ||
         title == "CAPTURING"))
      view.phase = (us / 120000) % 16;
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
    const uint16_t left = thinking     ? 0x923F
                          : talking    ? 0x327F
                          : connecting ? 0x3BDE
                                       : 0x5db5;
    const uint16_t right = thinking     ? 0xFB97
                           : talking    ? 0x46FA
                           : connecting ? 0x963F
                                        : 0x86da;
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

// Only the small badge changes while a reviewed photo is being sent.
// The status header, cancel target and image stay fixed.
constexpr Rect transfer_panel(Panel size) {
  return landscape(size) ? Rect{246, 33, 56, 70} : Rect{16, 237, 56, 70};
}
inline bool transfer_only(const View &before, const View &after) {
  if (after.screen != Screen::Sending || before.screen != Screen::Sending ||
      before.sample || after.sample)
    return false;
  View changed = before;
  changed.phase = after.phase;
  changed.ui.transfer = after.ui.transfer;
  changed.ui.percent = after.ui.percent;
  return changed == after;
}

// Clockwise from twelve o'clock, 64 sectors. Called on the annulus only.
constexpr int sector(int x, int y) {
  const int u = mag(x), v = mag(y);
  const int a = u <= v ? (v ? (8 * u + v / 2) / v : 0)
                       : 16 - (8 * v + u / 2) / u;
  const int b = y > 0 ? 32 - a : a;
  return (x < 0 ? 64 - b : b) & 63;
}

inline uint16_t transfer_pixel(Point p, Panel size, const View &v) {
  const auto panel = transfer_panel(size);
  if (!panel.contains(p)) return Rail;
  const int x = p.x - panel.x - 28, y = p.y - panel.y - 28;
  const auto stage = v.ui.transfer;
  const bool sending = stage == Transfer::Uploading;
  const bool looking = stage == Transfer::Recognizing;
  const auto ink = looking ? Gold : sending ? Accent : Blue;
  // Completed stages become mint dots. The active one is a wider pill.
  if (y >= 32) {
    for (int i = 0; i != 3; ++i) {
      const bool current = i == int(stage);
      const int dx = std::max(0, mag(x - 16 * (i - 1)) - (current ? 4 : 0));
      if (dx * dx + (y - 36) * (y - 36) <= 9)
        return current ? ink : i < int(stage) ? Accent : Key;
    }
    return Rail;
  }
  const int r = x * x + y * y;
  if (r > 20 * 20 && r <= 25 * 25) {
    const int tick = sector(x, y);
    if (sending)
      return tick < (v.ui.percent * 64 / 100) ? Accent : Key;
    // Indeterminate phases signal activity, never a guessed percentage.
    const int age = (4 * int(v.phase) + 64 - tick) & 63;
    return age < 5 ? ink : age < 17 ? blend(Key, ink, 17 - age) : Key;
  }
  if (r <= 16 * 16) {
    const int lift = sending ? (mag(int(v.phase) - 8) / 2 - 2) : 0;
    if (mark(looking ? 'i' : sending ? 'h' : 'W', x, y + lift))
      return ink;
  }
  return Rail;
}

inline uint16_t controls(Point p, Panel size, const View &view) {
  const bool wide = landscape(size);
  if (p.y < 26)
    return header(p, size, view);
  if (view.screen == Screen::Confirm) {
    int x = p.x - (wide ? 274 : 49), y = p.y - (wide ? 44 : 36);
    if (view.ui.target == 'z') {
      if (mark('d', x + 9, y))
        return Coral;
      if (mark('*', x - 10, y))
        return Gold;
    }
    if (view.ui.target != 'z' && mark(view.ui.target, x, y))
      return Coral;
    if (mag(y - (wide ? 95 : 0)) < 4)
      for (int i = -1; i <= 1; ++i)
        if (mag(x - i * 17 - (wide ? 0 : 70)) < 6)
          return i == 1 ? Gold : Key;
  }
  if (view.screen == Screen::Library || view.screen == Screen::Grid ||
      view.screen == Screen::Picture || view.screen == Screen::Delete ||
      view.screen == Screen::Confirm) {
    int n = int(std::strlen(view.buttons.data()));
    for (int i = 0; i < n; i++) {
      Rect b = shelf_key(size, view.screen, i, n);
      if (view.buttons[i] != ' ' && inside(b, p))
        return key_pixel(p, b, view.buttons[i], view);
    }
    return Rail;
  }
  auto key = touch_action(size, view.screen, p);
  if (key != Action::None)
    return key_pixel(p, button(size, view.screen, key), char(key), view);
  const int x = p.x - (wide ? 274 : 44);
#if PIKOO_LIVE_VIDEO
  if (view.screen == Screen::Preview) {
    // Static connection ring and camera indicator. Mic lives in the header.
    const int dx = p.x - (wide ? 274 : 44), dy = p.y - (wide ? 58 : 270);
    const int radius = dx * dx + dy * dy;
    const auto saved = view.ui.stored;
    if (radius >= 169 && radius <= 289)
      return saved == Mark::Failed ? Coral : saved == Mark::Busy ? Gold :
             view.ui.connected ? Accent : Blue;
    if (saved == Mark::Busy && mag(dx) <= 7 && mag(dy) <= 2) return Gold;
    if (saved == Mark::Failed && mark('!', dx, dy)) return Coral;
    if (saved == Mark::Good && mark('y', dx, dy)) return Accent;
    if (saved == Mark::None && view.ui.connected && dx*dx+dy*dy <= 16) return Accent;
    const int u = p.x - (wide ? 274 : 128), v = p.y - (wide ? 121 : 270);
    if ((mag(u + 4) <= 12 && mag(v) <= 10) ||
        (u >= 11 && u <= 19 && mag(v) <= u - 10))
      return view.ui.talking ? Coral : Muted;
    return Rail;
  }
#endif
  if (view.screen == Screen::Sending) {
    return transfer_pixel(p, size, view);
  } else if (view.screen == Screen::Review) {
    int dx = p.x - (wide ? 265 : 74), dy = p.y - (wide ? 157 : 306);
    auto color = view.fade ? Gold : Muted;
    if (mark('i', dx - 37, dy))
      return color;
    if (mag(dy) < 4)
      for (int i = -1; i <= 1; i++)
        if (mag(dx - i * 17) < 6)
          return i == 1 ? color : Key;
    if (view.title[0] && mark('!', dx + 30, dy))
      return Coral;
  } else if (view.screen == Screen::Answer) {
#if PIKOO_LIVE_VIDEO
    int y = p.y - (wide ? 43 : 236);
#else
    int y = p.y - (wide ? 50 : 260);
#endif
    for (int i : {-1, 1}) {
      Mark status = i < 0 ? view.ui.remembered : view.ui.stored;
      const int dx = x - i * 18;
      if (status == Mark::Busy && mag(dx) <= 6 && mag(y) <= 2)
        return Blue;
      if (status == Mark::Failed && mark('!', dx, y))
        return Coral;
      if (status == Mark::Good && mark(i < 0 ? '*' : 'y', dx, y))
        return i < 0 ? Gold : Accent;
    }
    y = p.y - (wide ? 87 : 290);
    if (view.ui.talking)
      for (int i = -2; i <= 2; i++)
        if (mag(x - i * 8) <= 2 && mag(y) < 5 + ((i + 2 + view.phase) % 5) * 2)
          return Accent;
  }
  return Rail;
}
inline uint16_t picture(Point p, Rect a, Frame f) {
  if (!f || !a.contains(p))
    return Background;
  const auto pixel = f.pixels[size_t((p.y - a.y) * f.height / a.height) * f.stride +
                             (p.x - a.x) * f.width / a.width];
  return f.wire_order ? __builtin_bswap16(pixel) : pixel;
}
inline uint16_t artwork(Point p, Panel size, const View &v, Frame f, Rect image,
                        bool sample, const Frame *tiles = nullptr,
                        const SetupCode *code = nullptr) {
  if (v.screen == Screen::WifiSetup) {
    bool wide = size.width > size.height;
    int x = p.x - (wide ? 8 : 12), y = p.y - (wide ? 12 : 8);
    if (code && x >= 0 && y >= 0 && x < 148 && y < 148)
      return code->dark(x / 4 - 4, y / 4 - 4) ? 0 : 0xffff;
    int cx = wide ? 238 : 86, top = wide ? 21 : 167;
    auto line = [&](std::string_view s, int dy, int scale = 2) {
      return text_at(p, s, cx - int(s.size()) * 3 * scale, top + dy, scale);
    };
    if (v.ui.target == 2) {
      int dx = x - 74, dy = y - 74;
      if (dx * dx + dy * dy < 48 * 48) {
        bool check = (dx >= -27 && dx <= -7 && std::abs(dy - dx - 25) <= 5) ||
                     (dx >= -7 && dx <= 29 && std::abs(dy + dx - 11) <= 5);
        return check ? Background : Accent;
      }
      return line("CONNECTED", 42) || line("SAVED", 70) ? Accent : Background;
    }
    if (line(v.ui.target ? "2  WEB" : "1  WIFI", 0)) return Accent;
    if (line("HOLD K1+K2 EXIT", 119, 1)) return White;
    if (v.ui.target) {
      if (line("192.168.4.1", 48)) return White;
    } else {
      if (line(std::string_view(v.agent.data()), 25) ||
          line(std::string_view(v.title.data(), 8), 60) ||
          line(std::string_view(v.title.data()+8, 8), 80)) return White;
    }
    return Background;
  }
  if (v.screen == Screen::Calibrate) {
    auto center = calibration_point(size, v.ui.target);
    int dx = p.x - center.x, dy = p.y - center.y, r = dx * dx + dy * dy;
    return (r < 20 || (r >= 121 && r < 196)) ? Accent : Background;
  }
  if (v.screen == Screen::Library && v.microphone && p.y < 26)
    return header(p, size, v);
  if (v.screen == Screen::Library)
    return p.y < size.height -
                       (landscape(size) || std::strlen(v.buttons.data()) < 4
                            ? 46
                            : 92)
               ? Background
               : controls(p, size, v);
  if (v.screen == Screen::Status) {
    if (p.y < 26)
      return header(p, size, v);
    int x = p.x - size.width / 2, y = p.y - size.height / 2;
    const std::string_view label(v.title.data());
    if (label == "CONNECTING" || label == "CAMERA STARTING" ||
        label == "CAPTURING") {
      int radius = 22 + mag(int(v.phase) - 8), d = x * x + y * y;
      return d <= radius * radius && d > (radius - 4) * (radius - 4)
                 ? Blue
                 : Background;
    }
    if (label == "THINKING") {
      for (int i = -1; i <= 1; i++) {
        int dx = x - 24 * i,
            h = 5 + mag(int((v.phase + 4 * i + 16) % 16) - 8) / 2;
        if (dx * dx + y * y < h * h)
          return i == 0 ? Gold : Blue;
      }
      return Background;
    }
    if (v.animated())
      return wave_pixel(p, size, v);
    if (label == "OFFLINE" || label == "MIC OFF" ||
        label == "CAMERA NOT READY") {
      if (mag(x + y) < 3 && mag(x) < 26)
        return Coral;
      return mark(label == "OFFLINE"   ? 'W'
                  : label == "MIC OFF" ? 'M'
                                       : 'c',
                  x / 3, y / 3)
                 ? White
                 : Background;
    }
    if (label == "SEE YOU SOON" || label == "READY" ||
        label == "HOLD CAMERA KEY")
      return mark(label == "HOLD CAMERA KEY" ? 'c' : '*', x / 2, y / 2)
                 ? Gold
                 : Background;
    int scale = int(label.size()) * 12 <= size.width - 8 ? 2 : 1;
    return text_at(p, label, size.width / 2 - int(label.size()) * 3 * scale,
                   size.height / 2 - 4 * scale, scale)
               ? White
               : Background;
  }
  if (v.screen == Screen::Grid) {
    for (int i = 0; i < 4; i++) {
      auto r = tile(size, i);
      if (!r.contains(p))
        continue;
      if (!tiles || !(v.ui.tiles & (1 << i)))
        return Background;
      int x = p.x - r.x - 15, y = p.y - r.y - 15;
      if ((v.ui.stars & (1 << i)) && x * x + y * y <= 13 * 13)
        return mark('*', x, y) ? Gold : Rail;
      if (v.ui.pressed == '1' + i &&
          (p.x < r.x + 3 || p.y < r.y + 3 || p.x >= r.x + r.width - 3 ||
           p.y >= r.y + r.height - 3))
        return Accent;
      return picture(p, r, tiles[i]);
    }
    if (landscape(size) ? p.x < 228 : (p.y >= 26 && p.y < 218))
      return Background;
    return controls(p, size, v);
  }
  if (!content(size).contains(p) ||
      (!landscape(size) && p.y >= 225 &&
       (v.screen == Screen::Delete || v.screen == Screen::Confirm ||
        v.screen == Screen::Picture)))
    return controls(p, size, v);
  if (sample && image.contains(p))
    return sample_pixel(p, image);
  return picture(p, image, f);
}
} // namespace board::lcd147::render
