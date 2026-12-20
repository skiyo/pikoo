// SPDX-License-Identifier: Apache-2.0
// Optional host-only contact sheet. Synthetic scenes are the only images.
// Pass the output PNG path and optionally --progress. No hardware or services.
#include "lcd147_render.hpp"

#include "lcd147.hpp"
#include <cairo.h>
#include <cassert>
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <array>
#include <vector>
using namespace board::lcd147;
using C = unsigned;
using D = double;
const C white = 0xfffdf6, ink = 0x182b3a;
const D pi = 3.141592654;
cairo_t *g;
void c(C x) {
  cairo_set_source_rgb(g, (x >> 16) / 255., ((x >> 8) & 255) / 255.,
                       (x & 255) / 255.);
}
void draw(C color, D w = 0) {
  c(color);
  if (w) {
    cairo_set_line_width(g, w);
    cairo_stroke(g);
  } else
    cairo_fill(g);
}
void box(D x, D y, D w, D h, D r, C color, D stroke = 0) {
  cairo_new_path(g);
  cairo_arc(g, x + w - r, y + r, r, -pi / 2, 0);
  cairo_arc(g, x + w - r, y + h - r, r, 0, pi / 2);
  cairo_arc(g, x + r, y + h - r, r, pi / 2, pi);
  cairo_arc(g, x + r, y + r, r, pi, 3 * pi / 2);
  cairo_close_path(g);
  draw(color, stroke);
}
void dot(D x, D y, D r, C col, D sw = 0) {
  cairo_new_path(g);
  cairo_arc(g, x, y, r, 0, pi * 2);
  draw(col, sw);
}
void oval(D x, D y, D a, D b, C col, D angle = 0) {
  cairo_save(g);
  cairo_translate(g, x, y);
  cairo_rotate(g, angle);
  cairo_scale(g, a, b);
  dot(0, 0, 1, col);
  cairo_restore(g);
}
void edges(std::initializer_list<D> pts, C col, D stroke = 0) {
  auto v = pts.begin();
  cairo_new_path(g);
  cairo_move_to(g, v[0], v[1]);
  for (v += 2; v < pts.end(); v += 2)
    cairo_line_to(g, v[0], v[1]);
  if (!stroke)
    cairo_close_path(g);
  draw(col, stroke);
}
void label(D x, D y, D size, const char *s, C col, bool bold = false) {
  cairo_select_font_face(g, "PingFang SC", CAIRO_FONT_SLANT_NORMAL,
                         bold ? CAIRO_FONT_WEIGHT_BOLD
                              : CAIRO_FONT_WEIGHT_NORMAL);
  cairo_set_font_size(g, size);
  c(col);
  cairo_move_to(g, x, y);
  cairo_show_text(g, s);
}
void cloud(D x, D y, D scale) {
  cairo_save(g);
  cairo_translate(g, x, y);
  cairo_scale(g, scale, scale);
  C col = 0xfff8e3;
  dot(-14, 0, 10, col);
  dot(0, -6, 16, col);
  dot(15, 0, 10, col);
  box(-33, 0, 64, 10, 5, col);
  cairo_restore(g);
}
void slide(Rect v, int scene) {
  cairo_save(g);
  cairo_rectangle(g, v.x, v.y, v.width, v.height);
  cairo_clip(g);
  cairo_translate(g, v.x, v.y);
  cairo_scale(g, v.width / 224., v.height / 168.);
  C sky[] = {0x62c5e4, 0xffb78f, 0x96d8cf, 0x53558d};
  C hill[] = {0x6693b2, 0xb4747a, 0x429686, 0x655388};
  C base[] = {0x177f7d, 0x714665, 0x135d62, 0x223359};
  box(0, 0, 224, 168, 0, sky[scene]);
  dot(184, 43, 21, scene == 3 ? 0xffe6a8 : 0xffefb4);
  if (scene != 3) {
    cloud(32, 35, .77);
    cloud(188, 70, .72);
    cloud(76, 67, .34);
  } else {
    dot(177, 35, 20, sky[3]);
    for (int i = 0; i < 20; i++)
      dot((i * 47) % 224, (i * 21) % 74 + 3, 1, white);
  }
  edges({0, 104, 28, 86, 56, 106, 90, 89, 132, 118, 176, 83, 224, 108, 224, 168,
         0, 168},
        hill[scene]);
  edges({162, 94, 176, 83, 192, 91, 179, 90, 176, 93, 172, 90}, white);
  edges({18, 92, 28, 86, 40, 95, 29, 91, 25, 94}, white);
  box(0, 120, 224, 48, 0, scene == 3 ? 0x3a6683 : 0x52acb8);
  for (int i = 0; i < 6; i++)
    box(153 + i % 2 * 6, 123 + 6 * i, 35 - i * 4, 2, 1, 0xffdf91);
  oval(-3, 179, 155, 58, base[scene], .12);
  oval(229, 189, 95, 57, base[scene], -.22);
  for (int i = 0; i < 4; i++) {
    D x = 6 + i * 15, y = 132 + i % 2 * 5;
    edges({x - 12, y, x, y - 24 - i * 4, x + 12, y}, 0x105363);
  }
  if (scene == 0) {
    for (int i : {-1, 1})
      edges({107.0 + i * 10, 92, 107.0 + i * 6, 109}, 0x683f3c, 1.7);
    box(100, 106, 14, 10, 2, 0x9e502d);
    box(98, 105, 18, 4, 1.5, 0xf9ae59);
    for (int i = 0; i < 4; i++) {
      D a = 42 - i * 11;
      C col[] = {0xdc5143, 0xffedbb, 0xff8748, 0xffcf58};
      cairo_new_path(g);
      cairo_move_to(g, 107, 14);
      cairo_curve_to(g, 107 - a, 14, 107 - a * 1.53, 52, 107 - a * .27, 95);
      cairo_line_to(g, 107 + a * .27, 95);
      cairo_curve_to(g, 107 + a * 1.53, 52, 107 + a, 14, 107, 14);
      draw(col[i]);
    }
    box(95, 92, 24, 5, 2, 0xc4543a);
    box(99, 97, 16, 4, 1.5, 0xf8b049);
  } else if (scene == 1) {
    edges({84, 120, 89, 34, 143, 120}, white);
    edges({79, 119, 37, 119, 82, 62}, 0xfb7954);
    edges({33, 123, 150, 123, 134, 139, 52, 139}, 0x274b60);
    edges({87, 34, 87, 17, 116, 25}, 0xef6956);
  } else if (scene == 2) {
    edges({110, 155, 97, 71}, 0x2a5e45, 7);
    oval(128, 121, 29, 11, 0x4d8a44, -.72);
    for (int i = 0; i < 12; i++)
      oval(98 + 30 * sin(i * pi / 6), 65 + 30 * cos(i * pi / 6), 13, 22,
           0xffce41, -i * pi / 6);
    dot(98, 65, 21, 0x82412b);
    dot(98, 65, 14, 0x9c5331);
  } else {
    edges({30, 170, 88, 59, 145, 170}, 0xfdad54);
    edges({88, 59, 148, 78, 194, 170, 145, 170}, 0xe67445);
    edges({54, 170, 88, 96, 122, 170}, 0x452f59);
    dot(90, 138, 7, 0xffd95e);
  }
  cairo_restore(g);
}

std::array<std::vector<uint16_t>, 4> pictures;
void fixtures() {
  for (int k = 0; k < 4; ++k) {
    auto surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 320, 240);
    g = cairo_create(surface);
    slide({0, 0, 320, 240}, k);
    cairo_surface_flush(surface);
    auto *rgb =
        reinterpret_cast<unsigned *>(cairo_image_surface_get_data(surface));
    for (int n = 0; n < 320 * 240; ++n) {
      auto b = rgb[n];
      pictures[k].push_back(((b >> 8) & 0xf800) | ((b >> 5) & 0x7e0) |
                            ((b >> 3) & 31));
    }
    cairo_destroy(g);
    cairo_surface_destroy(surface);
  }
}
void pass(int i, Transfer stage = Transfer::Uploading) {
  using namespace board::lcd147::render;
  const auto size = panel(90);
  const Screen stages[] = {Screen::Preview, Screen::Review,  Screen::Sending,
                           Screen::Answer,  Screen::Grid,    Screen::Picture,
                           Screen::Delete,  Screen::Confirm, Screen::Status,
                           Screen::Status,  Screen::Status,  Screen::Status};
  View v{90, stages[i], {}, {}, i >= 2, true, false};
  const char *status[] = {"LISTENING", "THINKING", "SPEAKING", "OFFLINE"};
  if (i >= 8)
    std::snprintf(v.title.data(), v.title.size(), "%s", status[i - 8]);
#if PIKOO_LIVE_VIDEO
  v.microphone = i==0 || i==8;
  v.ui.talking = i==0 || i==3;
#else
  v.microphone = i == 5 || i == 8;
  v.ui.talking = i == 3;
#endif
  if (i == 2) {
    v.ui.transfer = stage;
    v.ui.percent = 43;
  }
  v.ui.stored = i == 3 ? Mark::Good : Mark::None;
  v.ui.remembered = Mark::Good;
  v.ui.stars = 5;
  v.ui.tiles = 15;
  v.ui.target = 'f';
  const char *keys = i == 4   ? "cw<>"
                     : i == 5 ? "mid"
                     : i == 6 ? "dfzx"
                     : i == 7 ? "x"
                              : "";
#if PIKOO_LIVE_VIDEO
  if (i==4) keys="xw<>";
#endif
  std::snprintf(v.buttons.data(), v.buttons.size(), "%s", keys);
  VoiceWave wave;
  wave.update(v, .84f, 600000);
  Frame tiles[4];
  for (int j = 0; j < 4; j++)
    tiles[j] = {pictures[j].data(), 320, 240, 320};
  auto frame = tiles[i < 5 ? 0 : 2];
  auto screen = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 320, 172);
  auto *pixels =
      reinterpret_cast<unsigned *>(cairo_image_surface_get_data(screen));
  for (int y = 0; y < 172; ++y)
    for (int x = 0; x < 320; ++x) {
      unsigned b = artwork({x, y}, size, v, frame, fit(viewport(size), frame),
                           false, tiles);
      pixels[y * 320 + x] = ((b >> 11) * 255 / 31 << 16) |
                            (((b >> 5) & 63) * 255 / 63 << 8) |
                            (b & 31) * 255 / 31;
    }
  cairo_surface_mark_dirty(screen);
  cairo_set_source_surface(g, screen, 0, 0);
  cairo_pattern_set_filter(cairo_get_source(g), CAIRO_FILTER_NEAREST);
  cairo_paint(g);
  cairo_surface_destroy(screen);
}
int main(int argc, char **argv) {
  const bool progress = argc == 3 && std::string_view(argv[2]) == "--progress";
  assert(argc == 2 || progress);
  fixtures();
  const int W = 1060, H = progress ? 235 : 940;
  auto paper = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W * 2, H * 2);
  g = cairo_create(paper);
  cairo_scale(g, 2, 2);
  cairo_set_line_join(g, CAIRO_LINE_JOIN_ROUND);
  cairo_set_line_cap(g, CAIRO_LINE_CAP_ROUND);
  box(0, 0, W, H, 0, 0xf2f4f6);
  const char *s[] = {"01   取景  /  点白圈或按 K3",
                     "02   复核  /  点对勾或按 K3 识图",
                     "03   上传中  /  可取消",
                     "04   已保存并记住  /  语音讲解",
                     "05   相册  /  点选一张照片",
                     "06   看图聊天  /  长按 K1 开启或结束",
                     "07   分开管理原图和记忆",
                     "08   确认页  /  新按一次 K3",
                     "09   正在听",
                     "10   思考中",
                     "11   正在说",
                     "12   网络异常"};
#if PIKOO_LIVE_VIDEO
  s[0]="01   通话取景  /  白圈或 K3 存卡";
  s[1]="02   相册复核  /  对勾或 K3 识图";
  s[3]="04   记忆回执  /  点喇叭听讲解";
  s[4]="05   待机长按 K3 进入作品库";
  s[5]="06   查看原图  /  点眼睛复核";
#endif
  const char *steps[] = {"01   连接服务", "02   上传照片", "03   等待识别"};
  for (int j = 0; j < (progress ? 3 : 12); j++) {
    int x = 23 + 347 * (j % 3), y = 45 + 232 * (j / 3);
    label(x, y - 17, 14, progress ? steps[j] : s[j], ink, true);
    box(x - 4, y - 4, 328, 180, 12, 0x080e18);
    cairo_save(g);
    cairo_translate(g, x, y);
    cairo_rectangle(g, 0, 0, 320, 172);
    cairo_clip(g);
    if (progress)
      pass(2, static_cast<Transfer>(j));
    else
      pass(j);
    cairo_restore(g);
  }
  assert(cairo_status(g) == CAIRO_STATUS_SUCCESS);
  assert(cairo_surface_write_to_png(paper, argv[1]) == CAIRO_STATUS_SUCCESS);
  cairo_destroy(g);
  cairo_surface_destroy(paper);
}
