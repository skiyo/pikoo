// JD9853 panel and status/preview view.
#include "display.hpp"
#include "hardware_io.hpp"
#include "hardware_profile.hpp"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_timer.h"
#include "freertos/semphr.h"
#include "jd9853_init.hpp"
#include "lcd147.hpp"
#include "nvs.h"
#include "status_font.hpp"
#if PIKOO_HAS_CAMERA
#include "photo_text.hpp"
#endif
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace board {
using namespace pikoo::hardware;
namespace {
constexpr int rows = 16;
constexpr auto mode = LEDC_LOW_SPEED_MODE;
constexpr auto channel = LEDC_CHANNEL_0;
esp_lcd_panel_io_handle_t io;
SemaphoreHandle_t sent;
uint16_t *strip;
std::atomic<int> level{70}, angle{Screen.rotation};
std::atomic<bool> saved{false}, backlight_visible{false};
std::atomic<int64_t> demo_until{0};
std::atomic<lcd147::Screen> demo_mode{lcd147::Screen::Status};
std::atomic<uint32_t> render_us{0}, transfer_us{0};
std::mutex light_mutex;
bool enabled = true, suspended = false;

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
std::optional<View> previous;
uint64_t previous_frame = 0;

bool color_done(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t *,
                void *) {
  BaseType_t task_woken = pdFALSE;
  xSemaphoreGiveFromISR(sent, &task_woken);
  return task_woken == pdTRUE;
}
esp_err_t backlight(int percent) {
  // All callers hold light_mutex, so an immediate update needs no fade service.
  auto status = ledc_set_duty(mode, channel, percent * 1023 / 100);
  if (status == ESP_OK)
    status = ledc_update_duty(mode, channel);
  if (status == ESP_OK)
    backlight_visible = percent > 0;
  return status;
}
esp_err_t address(lcd147::Panel size, int y, int height) {
  const int x_first = size.x_offset, x_last = x_first + size.width - 1;
  const int y_first = size.y_offset + y, y_last = y_first + height - 1;
  const uint8_t columns[]{uint8_t(x_first >> 8), uint8_t(x_first),
                          uint8_t(x_last >> 8), uint8_t(x_last)};
  const uint8_t lines[]{uint8_t(y_first >> 8), uint8_t(y_first),
                        uint8_t(y_last >> 8), uint8_t(y_last)};
  const auto status = esp_lcd_panel_io_tx_param(io, 0x2a, columns, sizeof(columns));
  return status == ESP_OK
             ? esp_lcd_panel_io_tx_param(io, 0x2b, lines, sizeof(lines))
             : status;
}

constexpr uint16_t Background = 0x1042, Overlay = 0x21c6, White = 0xef7d;
constexpr uint16_t Accent = 0xd7ac, Muted = 0x7c0e;

std::array<char, 10> name(std::string_view text, bool landscape) {
  std::array<char, 10> label{};
  const size_t limit = landscape ? label.size() - 1 : 6;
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

bool text_at(lcd147::Point p, std::string_view text, int x, int y,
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

uint16_t sample_pixel(lcd147::Point point, lcd147::Rect area) {
  const int dx = point.x - area.x - area.width / 2;
  const int dy = point.y - area.y - area.height / 2;
  const int radius = area.height / 3;
  if (dx * dx + dy * dy <= radius * radius)
    return 0xffe0;
  return dy < 0 ? (dx < 0 ? 0x07ff : 0x001f) : (dx < 0 ? 0xf800 : 0x07e0);
}

struct StatusBadge {
  std::string_view agent;
  lcd147::Rect box;
  int wifi_x, usb_x;
};

StatusBadge status_badge(lcd147::Panel size, std::string_view agent) {
  const int right = size.width - 6;
  const int usb_x = right - 30;
  const int wifi_x = right - 70;
  const int left = wifi_x - 20 - int(agent.size()) * 12;
  return {agent, {left, 5, right - left, 28}, wifi_x, usb_x};
}

bool badge_contains(lcd147::Rect box, lcd147::Point p) {
  if (!box.contains(p))
    return false;
  const int dx = std::min(p.x - box.x, box.x + box.width - 1 - p.x);
  const int dy = std::min(p.y - box.y, box.y + box.height - 1 - p.y);
  return dx >= 4 || dy >= 4 ||
         (4 - dx) * (4 - dx) + (4 - dy) * (4 - dy) <= 16;
}

uint16_t status_pixel(lcd147::Point p, const StatusBadge &badge,
                      const View &view) {
  if (text_at(p, badge.agent, badge.box.x + 8, 12, 2))
    return White;
  for (int bar = 0; bar < 3; ++bar) {
    const int height = 5 + 4 * bar;
    if (lcd147::Rect{badge.wifi_x + 6 * bar, 25 - height, 3, height}.contains(p))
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
    const int x = p.x - badge.usb_x, y = p.y - 10;
    if (y >= 0 && y < int(std::size(usb_symbol)) && x >= 0 &&
        x < int(usb_symbol[y].size()) && usb_symbol[y][x] == '#')
      return White;
  }
  return Overlay;
}

uint16_t artwork(lcd147::Point p, lcd147::Panel size, const View &view,
                 const StatusBadge &badge, lcd147::Frame frame,
                 lcd147::Rect image, bool sample) {
  if (view.screen != lcd147::Screen::Review && view.screen != lcd147::Screen::Sending &&
      badge_contains(badge.box, p))
    return status_pixel(p, badge, view);

  if (view.screen == lcd147::Screen::Status) {
    const int scale = size.width > size.height ? 2 : 1;
    const std::string_view title(view.title.data());
    const int left = (size.width - int(title.size()) * 6 * scale) / 2;
    int center = size.height / 2;
    if (view.wave_color) {
      const int dx = p.x - size.width / 2 + 63;
      if (dx >= 0 && dx < 130) {
        const int x = dx % 10 - 3;
        const int y = std::max(0, std::abs(p.y - center + 5) - view.bars[dx / 10]);
        if (x*x + y*y <= 9)
          return view.wave_color;
      }
      center += 49;
    }
    return text_at(p, title, left, center - 4 * scale, scale)
               ? White : Background;
  }

  if (view.screen == lcd147::Screen::Review || view.screen == lcd147::Screen::Sending) {
    const bool pending = view.screen == lcd147::Screen::Sending;
    if (!pending && p.x >= size.width - 52 && p.y < 32 && view.countdown[0])
      return text_at(p, view.countdown.data(), size.width - 44, 9, 2) ? White : Overlay;
    const std::string_view banner = pending ? "ANALYZING" : view.title.data();
    const int width = int(banner.size()) * 6;
    if (width && lcd147::Rect{(size.width - width) / 2 - 6,
                              size.height - 22, width + 12, 19}.contains(p))
      return text_at(p, banner, (size.width - width) / 2, size.height - 16)
                 ? White : Overlay;
    for (const auto action : {lcd147::Action::Retake, lcd147::Action::Send,
                              lcd147::Action::Cancel}) {
      if (pending && action != lcd147::Action::Cancel)
        continue;
      const auto box = lcd147::review_button(size, action);
      if (!box.contains(p))
        continue;
      const bool sending = action == lcd147::Action::Send;
      const bool cancelling = action == lcd147::Action::Cancel;
      if (!cancelling && !view.fade)
        continue;
      const int x = p.x - box.x - box.width / 2, y = p.y - box.y - 24;
      if (x * x + y * y <= 19 * 19) {
        const auto light = [fade=view.fade](uint16_t color) -> uint16_t {
          return (((color >> 11) * fade / 6) << 11) |
                 ((((color >> 5) & 63) * fade / 6) << 5) |
                 ((color & 31) * fade / 6);
        };
        const int radius = x * x + y * y;
        // A light check and a circular return arrow stay legible at 320x172.
        if (cancelling)
          return (std::abs(x - y) <= 1 || std::abs(x + y) <= 1) &&
                         std::abs(x) <= 6 && std::abs(y) <= 6 ? White : Overlay;
        if (sending)
          return (x >= -7 && x <= -2 && std::abs(y - x - 6) <= 1) ||
                         (x >= -3 && x <= 8 && std::abs(y + x - 1) <= 1)
                     ? Background : light(0x3ECF);
        return (radius >= 41 && radius <= 68 && (x < 4 || y > -1)) ||
                       (x >= 1 && x <= 7 && y >= -8 && y <= -3 && x + y <= 1)
                   ? light(White) : light(Overlay);
      }
    }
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
} // namespace

esp_err_t display_init() {
  auto config_backlight = [] {
    ledc_timer_config_t timer{};
    timer.speed_mode = mode;
    timer.duty_resolution = LEDC_TIMER_10_BIT;
    timer.timer_num = LEDC_TIMER_0;
    timer.freq_hz = 20000;
    timer.clk_cfg = LEDC_AUTO_CLK;
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), "display",
                        "backlight timer");
    ledc_channel_config_t light{};
    light.gpio_num = Panels[0].backlight;
    light.speed_mode = mode;
    light.channel = channel;
    light.timer_sel = LEDC_TIMER_0;
    return ledc_channel_config(&light);
  };
  ESP_RETURN_ON_ERROR(config_backlight(), "display", "backlight");
  ESP_RETURN_ON_ERROR(write(Panels[0].reset, true), "display", "panel reset");
  vTaskDelay(pdMS_TO_TICKS(20));
  ESP_RETURN_ON_ERROR(write(Panels[0].reset, false), "display", "panel reset");
  vTaskDelay(pdMS_TO_TICKS(50));
  spi_bus_config_t bus{};
  bus.mosi_io_num = DisplayBus.mosi;
  bus.miso_io_num = GPIO_NUM_NC;
  bus.sclk_io_num = DisplayBus.sck;
  bus.quadwp_io_num = bus.quadhd_io_num = GPIO_NUM_NC;
  bus.max_transfer_sz = std::max(Screen.width, Screen.height) * rows * sizeof(uint16_t);
  ESP_RETURN_ON_ERROR(spi_bus_initialize((DisplayBus.port == 2 ? SPI2_HOST : SPI3_HOST), &bus, SPI_DMA_CH_AUTO),
                      "display", "SPI bus");
  sent = xSemaphoreCreateBinary();
  strip = static_cast<uint16_t *>(
      heap_caps_malloc(bus.max_transfer_sz, MALLOC_CAP_DMA));
  if (!sent || !strip)
    return ESP_ERR_NO_MEM;
  esp_lcd_panel_io_spi_config_t config{};
  config.cs_gpio_num = Panels[0].cs;
  config.dc_gpio_num = Screen.dc;
  config.pclk_hz = Screen.clock_hz;
  config.trans_queue_depth = 1;
  config.lcd_cmd_bits = config.lcd_param_bits = 8;
  config.on_color_trans_done = color_done;
  ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi((DisplayBus.port == 2 ? SPI2_HOST : SPI3_HOST), &config, &io),
                      "display", "SPI panel");
  // After the external reset, initialize the controller as in the board demo.
  ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, 0x01, nullptr, 0),
                      "display", "JD9853 software reset");
  vTaskDelay(pdMS_TO_TICKS(20));
  ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, 0x11, nullptr, 0),
                      "display", "JD9853 sleep out");
  vTaskDelay(pdMS_TO_TICKS(100));
  const uint8_t orientation = 0;
  const uint8_t rgb565 = 0x55;
  ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, 0x36, &orientation, 1),
                      "display", "JD9853 scan order");
  ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, 0x3a, &rgb565, 1),
                      "display", "JD9853 pixel format");
  for (const auto &command : jd9853_init) {
    ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, command.command,
                                                  command.data, command.size),
                        "display", "JD9853 initialization");
    if (command.delay_ms)
      vTaskDelay(pdMS_TO_TICKS(command.delay_ms));
  }
  nvs_handle_t nvs;
  if (nvs_open("pikoo", NVS_READONLY, &nvs) == ESP_OK) {
    int32_t brightness;
    if (nvs_get_i32(nvs, "brightness", &brightness) == ESP_OK &&
        brightness >= 0 && brightness <= 100)
      level = brightness;
    nvs_close(nvs);
  }
  ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, 0x29, nullptr, 0),
                      "display", "display on");
  ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, 0x21, nullptr, 0),
                      "display", "invert");
  return esp_lcd_panel_io_tx_param(io, 0x29, nullptr, 0);
}

namespace lcd147 {
void suspend(bool sleeping) {
  if (suspended == sleeping)
    return;
  // Both drawing and LCD sleep commands run on the graphics task.
  static int64_t sleep_at = 0;
  if (sleeping) {
    {
      std::lock_guard<std::mutex> lock(light_mutex);
      suspended = true;
      backlight(0);
    }
    esp_lcd_panel_io_tx_param(io, 0x28, nullptr, 0);
    esp_lcd_panel_io_tx_param(io, 0x10, nullptr, 0);
    sleep_at = esp_timer_get_time();
  } else {
    const auto elapsed_ms = (esp_timer_get_time() - sleep_at) / 1000;
    if (elapsed_ms < 120)
      vTaskDelay(pdMS_TO_TICKS(120 - elapsed_ms));
    esp_lcd_panel_io_tx_param(io, 0x11, nullptr, 0);
    vTaskDelay(pdMS_TO_TICKS(120));
    esp_lcd_panel_io_tx_param(io, 0x29, nullptr, 0);
    previous.reset();
    std::lock_guard<std::mutex> lock(light_mutex);
    suspended = false;
    backlight(enabled ? level.load() : 0);
  }
}

bool draw(const Scene &scene) {
  const auto started = esp_timer_get_time();
  const auto demo_screen = demo();
  const bool sample = demo_screen != Screen::Status && scene.screen == Screen::Status &&
      !scene.frame &&
      std::strcmp(scene.status, "LISTENING") != 0 &&
      std::strcmp(scene.status, "SPEAKING") != 0;
  const auto angle = rotation();
  const auto size = panel(angle);
  View view{angle, sample ? demo_screen : scene.screen,
            name(scene.agent, size.width > size.height), {}, scene.wifi,
            scene.usb_host, sample};
  std::snprintf(view.title.data(), view.title.size(), "%s", scene.status);
  view.fade = scene.fade;
  if (scene.remaining)
    std::snprintf(view.countdown.data(), view.countdown.size(), "%uS", scene.remaining % 100);
  const std::string_view status(scene.status);
  if (view.screen == Screen::Status &&
      (status == "SPEAKING" || status == "LISTENING" || status == "THINKING")) {
    view.wave_color = status == "SPEAKING" ? 0x659F : status == "THINKING" ? 0xB4BF : 0x4F36;
    const float phase = (started / 100000 % 64) * .392699f;
    for (int i = 0; i < 13; ++i) {
      const float wave = .55f + .45f * std::sin(phase + i * 1.1f);
      view.bars[i] = 1 + int((10 + 22 * scene.level) * (1 - std::abs(i-6) / 8.f) * wave);
    }
  }
  if ((!scene.frame || scene.frame_id) && scene.frame_id == previous_frame &&
      previous && view == *previous)
    return true;
  const auto badge = status_badge(size, view.agent.data());
  if (!previous || view.rotation != previous->rotation) {
    if (esp_lcd_panel_io_tx_param(io, 0x36, &size.madctl, 1) != ESP_OK)
      return false;
  }
  const auto image = fit(viewport(size), scene.frame);
#if PIKOO_HAS_CAMERA
  const PhotoText answer(scene.answer, size.width, size.height);
#endif
  int64_t rendering = 0;
  for (int y = 0; y < size.height; y += rows) {
    const int count = std::min(rows, size.height - y);
    const auto slice = esp_timer_get_time();
    for (int j = 0; j < count; ++j)
      for (int x = 0; x < size.width; ++x)
        strip[j * size.width + x] =
            __builtin_bswap16(artwork({x, y + j}, size, view, badge,
                                        scene.frame, image, sample));
#if PIKOO_HAS_CAMERA
    if (scene.screen == Screen::Answer)
      answer.draw(strip, size.width, y, count, __builtin_bswap16(White));
#endif
    rendering += esp_timer_get_time() - slice;
    if (address(size, y, count) != ESP_OK ||
        esp_lcd_panel_io_tx_color(
            io, 0x2c, strip, size.width * count * sizeof(uint16_t)) != ESP_OK) {
      previous.reset();
      return false;
    }
    // Do not reuse the DMA buffer before its transaction completes.
    xSemaphoreTake(sent, portMAX_DELAY);
  }
  // A frame producer may overwrite the same buffer with its next image.
  previous = view;
  previous_frame = scene.frame_id;
  render_us = rendering;
  transfer_us = esp_timer_get_time() - started;
  std::lock_guard<std::mutex> lock(light_mutex);
  if (enabled)
    backlight(level);
  return true;
}

void show_demo(Screen screen) {
  demo_mode = screen;
  demo_until = esp_timer_get_time() + 15 * 1000 * 1000;
}

Screen demo() {
  return esp_timer_get_time() < demo_until.load() ? demo_mode.load() : Screen::Status;
}

int rotation() { return angle; }
bool screen_visible() { return backlight_visible; }
} // namespace lcd147

void display_frame(const pikoo::eyes::Pose &, const char *status) {
  lcd147::draw({"PIKOO", status, false});
}
void display_sample() { lcd147::show_demo(lcd147::Screen::Preview); }
void display_enable(bool on) {
  std::lock_guard<std::mutex> lock(light_mutex);
  enabled = on;
  backlight(on && !suspended ? level.load() : 0);
}
esp_err_t set_brightness(int percent) {
  std::lock_guard<std::mutex> lock(light_mutex);
  saved = false;
  if (!enabled || percent < 0 || percent > 100)
    return ESP_ERR_INVALID_ARG;
  auto status = suspended ? ESP_OK : backlight(percent);
  if (status != ESP_OK)
    return status;
  level = percent;
  nvs_handle_t nvs;
  if (nvs_open("pikoo", NVS_READWRITE, &nvs) == ESP_OK) {
    saved = nvs_set_i32(nvs, "brightness", percent) == ESP_OK &&
            nvs_commit(nvs) == ESP_OK;
    nvs_close(nvs);
  }
  return ESP_OK;
}
int brightness() { return level; }
bool brightness_saved() { return saved; }
void display_rotation(int degrees) {
  if (degrees == 0 || degrees == 90 || degrees == 180 || degrees == 270)
    angle = degrees;
}
float display_fps() { return 0; }
uint32_t display_render_us() { return render_us; }
uint32_t display_transfer_us() { return transfer_us; }
} // namespace board
