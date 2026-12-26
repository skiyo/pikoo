// JD9853 panel and status/preview view.
#include "display.hpp"
#include "hardware_io.hpp"
#include "hardware_profile.hpp"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_rom_sys.h"
#include "jd9853_backlight.hpp"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_timer.h"
#include "freertos/semphr.h"
#include "jd9853_init.hpp"
#include "lcd147.hpp"
#include "nvs.h"
#include "lcd147_render.hpp"
#if PIKOO_HAS_CAMERA || PIKOO_HAS_SD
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
constexpr int rows = lcd147::TransferRows;
constexpr int strip_bytes = std::max(Screen.width, Screen.height) * rows * sizeof(uint16_t);
// Keep the camera frame in PSRAM, but never run a whole SPI transfer
// out of it while camera DMA is writing the next frame. Each strip gets
// its own address window and uses the same bounded internal DMA buffer.
constexpr auto mode = LEDC_LOW_SPEED_MODE;
constexpr auto channel = LEDC_CHANNEL_0;
esp_lcd_panel_io_handle_t io;
SemaphoreHandle_t sent;
std::atomic<bool> quarantined{false}, panel_fault{false};
uint16_t *strip;
std::atomic<int> level{70}, angle{Screen.rotation};
std::atomic<bool> saved{false}, suspended{false};
std::atomic<int64_t> demo_until{0};
std::atomic<lcd147::Screen> demo_mode{lcd147::Screen::Status};
std::atomic<uint32_t> render_us{0}, transfer_us{0};
std::mutex light_mutex;
bool enabled = true;

using namespace lcd147::render;
std::optional<View> previous;
uint64_t previous_frame = 0;
bool previous_qvga = false;

bool color_done(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t *,
                void *) {
  BaseType_t task_woken = pdFALSE;
  xSemaphoreGiveFromISR(sent, &task_woken);
  return task_woken == pdTRUE;
}
// LCD_BL is active high. Automatic light sleep normally isolates GPIOs,
// so PWM duty zero by itself cannot keep this pad low between key scans.
struct LightPin {
  static constexpr auto pin = static_cast<gpio_num_t>(Panels[0].backlight);
  bool routed = false;

  bool low() const { return gpio_get_level(pin) == 0; }
  bool clamp_low() {
    if (!routed) {
      // Drive the pin before probing touch, even on an absent/faulty panel.
      if (gpio_set_level(pin, 0) != ESP_OK ||
          gpio_set_direction(pin, GPIO_MODE_INPUT_OUTPUT) != ESP_OK ||
          gpio_hold_dis(pin) != ESP_OK)
        return false;
    } else if (ledc_stop(mode, channel, 0) != ESP_OK) {
      return false;
    }
    // Exempt just LCD_BL from the sleep GPIO switch. Keep the PWM clock
    // off. Never latch the high part of a previous 20 kHz pulse.
    if (gpio_sleep_sel_dis(pin) != ESP_OK || gpio_input_enable(pin) != ESP_OK)
      return false;
    esp_rom_delay_us(60);
    if (!low() || gpio_hold_en(pin) != ESP_OK) return false;
    return low();
  }
  bool pwm(int percent) {
    // Program the channel behind the hold, then expose the new duty.
    return routed && ledc_set_duty(mode, channel, percent * 1023 / 100) == ESP_OK &&
           ledc_update_duty(mode, channel) == ESP_OK && gpio_hold_dis(pin) == ESP_OK;
  }
};
lcd147::Backlight<LightPin> light;

std::atomic<bool> reduced{false};
int effective(int value) { return reduced ? lcd147::dimmed(value) : value; }
bool present_frame() {
  std::lock_guard<std::mutex> lock(light_mutex);
  if (!enabled || suspended || panel_fault || quarantined) return false;
  if (light.present(effective(level)) && !panel_fault)
    return true;
  panel_fault = true;
  light.blank();
  return false;
}
esp_err_t address(lcd147::Panel size, int x, int y, int width, int height) {
  const int x_first = size.x_offset + x, x_last = x_first + width - 1;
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

} // namespace

void lcd147::prepare_standby() {
  std::lock_guard<std::mutex> lock(light_mutex);
  if (!light.blank()) panel_fault = true;
}

static esp_err_t start_panel() {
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
  ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, 0x29, nullptr, 0),
                      "display", "display on");
  ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, 0x21, nullptr, 0),
                      "display", "invert");
  return esp_lcd_panel_io_tx_param(io, 0x29, nullptr, 0);
}
esp_err_t display_init() {
  if (panel_fault) return ESP_FAIL;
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
  light.pin.routed = true;
  ESP_RETURN_ON_ERROR(write(Panels[0].reset, true), "display", "panel reset");
  vTaskDelay(pdMS_TO_TICKS(20));
  ESP_RETURN_ON_ERROR(write(Panels[0].reset, false), "display", "panel reset");
  vTaskDelay(pdMS_TO_TICKS(50));
  spi_bus_config_t bus{};
  bus.mosi_io_num = DisplayBus.mosi;
  bus.miso_io_num = GPIO_NUM_NC;
  bus.sclk_io_num = DisplayBus.sck;
  bus.quadwp_io_num = bus.quadhd_io_num = GPIO_NUM_NC;
  bus.max_transfer_sz = strip_bytes;
  bus.isr_cpu_id = ESP_INTR_CPU_AFFINITY_1;
  ESP_RETURN_ON_ERROR(spi_bus_initialize((DisplayBus.port == 2 ? SPI2_HOST : SPI3_HOST), &bus, SPI_DMA_CH_AUTO),
                      "display", "SPI bus");
  sent = xSemaphoreCreateBinary();
  strip = static_cast<uint16_t *>(
      heap_caps_malloc(strip_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA));
  if (!sent || !strip)
    return ESP_ERR_NO_MEM;
  esp_lcd_panel_io_spi_config_t config{};
  config.cs_gpio_num = Panels[0].cs;
  config.dc_gpio_num = Screen.dc;
  config.pclk_hz = Screen.clock_hz;
  // JD9853 four-wire writes need CS setup/hold of 15 ns. A full
  // clock on either side keeps that margin at 40 MHz (25 ns).
  config.cs_ena_pretrans = 1;
  config.cs_ena_posttrans = 1;
  config.trans_queue_depth = 1;
  config.lcd_cmd_bits = config.lcd_param_bits = 8;
  config.on_color_trans_done = color_done;
  ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi((DisplayBus.port == 2 ? SPI2_HOST : SPI3_HOST), &config, &io),
                      "display", "SPI panel");
  nvs_handle_t nvs;
  if (nvs_open("pikoo", NVS_READONLY, &nvs) == ESP_OK) {
    int32_t brightness;
    if (nvs_get_i32(nvs, "brightness", &brightness) == ESP_OK &&
        brightness >= 0 && brightness <= 100)
      level = brightness;
    nvs_close(nvs);
  }
  return start_panel();
}

namespace lcd147 {
bool transfer_healthy() { return !quarantined && !panel_fault; }
bool panel_asleep() { return suspended; }
bool backlight_held_low() { return light.held_low(); }
bool backlight_signal_high() {
  // USB diagnosis only. A single low sample is also possible during PWM.
  // Watch more than two 20 kHz periods, without polling in standby.
  const auto start = esp_timer_get_time();
  do {
    if (!light.pin.low()) return true;
  } while (esp_timer_get_time() - start < 110);
  return false;
}
void isolate_display() {
  // The session watchdog must never wait on an unresponsive graphics task.
  panel_fault = true;
  std::unique_lock<std::mutex> lock(light_mutex, std::try_to_lock);
  if (lock) light.blank();
}
bool recover_panel() {
  if (!sent || !io || !strip) return false;
  // If late, leave ownership with SPI. No reset, tx_param or buffer reuse
  // is allowed until the original color completion was consumed.
  if (quarantined && xSemaphoreTake(sent,pdMS_TO_TICKS(250))!=pdTRUE)
    return false;
  quarantined = false;
  previous.reset();
  {
    std::lock_guard<std::mutex> guard(light_mutex);
    if (!light.blank()) return false;
  }
  if (write(Panels[0].reset,true)!=ESP_OK) return false;
  vTaskDelay(pdMS_TO_TICKS(20));
  if (write(Panels[0].reset,false)!=ESP_OK) return false;
  vTaskDelay(pdMS_TO_TICKS(50));
  if (start_panel()!=ESP_OK) return false;
  suspended=false;
  panel_fault=false;
  return true;
}
uint32_t backlight_errors() { return light.errors; }

void dim(bool value) {
  if (reduced.exchange(value) == value)
    return;
  std::lock_guard<std::mutex> guard(light_mutex);
  if (enabled && !suspended && !light.brightness(effective(level)))
    panel_fault = true;
}
void suspend(bool sleeping) {
  // Only graphics sends panel commands. Clamp the backlight independently
  // of SPI health and before the display task can park.
  static int64_t sleep_at = 0;
  if (sleeping) {
    {
      std::lock_guard<std::mutex> lock(light_mutex);
      if (!light.blank()) panel_fault = true;
    }
    if (suspended || !transfer_healthy()) return;
    if (esp_lcd_panel_io_tx_param(io, 0x28, nullptr, 0) != ESP_OK ||
        esp_lcd_panel_io_tx_param(io, 0x10, nullptr, 0) != ESP_OK)
      panel_fault = true;
    else
      suspended = true;
    sleep_at = esp_timer_get_time();
  } else {
    if (!suspended || !transfer_healthy()) return;
    const auto elapsed_ms = (esp_timer_get_time() - sleep_at) / 1000;
    if (elapsed_ms < 120)
      vTaskDelay(pdMS_TO_TICKS(120 - elapsed_ms));
    if (esp_lcd_panel_io_tx_param(io, 0x11, nullptr, 0) != ESP_OK) {
      panel_fault = true;
      return;
    }
    vTaskDelay(pdMS_TO_TICKS(120));
    if (esp_lcd_panel_io_tx_param(io, 0x29, nullptr, 0) != ESP_OK) {
      panel_fault = true;
      return;
    }
    previous.reset();
    // Leave the pad held low until the full first frame has drained.
    suspended = false;
  }
}

static bool send_pixels(Panel size, Rect region, const Scene &scene) {
  if (address(size, region.x, region.y, region.width, region.height) != ESP_OK ||
      esp_lcd_panel_io_tx_color(
          io, 0x2c, strip,
          region.width * region.height * sizeof(uint16_t)) != ESP_OK) {
    previous.reset();
    return false;
  }
  // Do not reuse the DMA buffer before its transaction completes.
  if (xSemaphoreTake(sent, pdMS_TO_TICKS(120)) != pdTRUE) {
    // DMA may still own the strip. No more SPI calls or writes
    // until the original transaction actually signals completion.
    quarantined = true;
    previous.reset();
    if (xSemaphoreTake(sent, pdMS_TO_TICKS(250)) == pdTRUE) {
      quarantined = false; // repaint from row zero on the next frame
    }
    return false;
  }
  if (scene.strip_done) scene.strip_done();
  return true;
}

bool draw(const Scene &scene) {
  if (!transfer_healthy() || suspended) return false;
  const auto started = esp_timer_get_time();
  const auto demo_screen = demo();
  const bool sample = demo_screen != Screen::Status && scene.screen == Screen::Status &&
      !scene.frame &&
      std::strcmp(scene.status, "LISTENING") != 0 &&
      std::strcmp(scene.status, "SPEAKING") != 0;
  const auto angle = rotation();
  const auto size = panel(angle);
  View view{angle,      sample ? demo_screen : scene.screen,
            {},         {},
            scene.wifi, scene.usb_host,
            sample};
  std::snprintf(view.title.data(), view.title.size(), "%s", scene.status);
  if (scene.screen == Screen::WifiSetup)
    std::copy_n(scene.agent.begin(), std::min(scene.agent.size(), view.agent.size()-1),
                view.agent.begin());
  view.ui = scene.ui;
  view.fade = scene.fade;
  std::copy_n(scene.buttons.begin(),
              std::min(scene.buttons.size(), view.buttons.size() - 1),
              view.buttons.begin());
  view.microphone = scene.microphone;
  static VoiceWave wave;
  wave.update(view, scene.level, started);
  // Repaint just the moving band when the status and connection icons are unchanged.
  const bool wave_only = view.screen == Screen::Status && view.animated() &&
                         previous && previous->same_layout(view);
  const bool qvga = qvga_preview(view, scene.frame, scene.frame_id);
  const bool same_preview = qvga && previous_qvga && previous.has_value();
  const bool header_dirty = same_preview && preview_header_only(*previous, view);
#if PIKOO_LIVE_VIDEO
  const bool badge_dirty = same_preview && preview_badge_only(*previous, view);
#else
  constexpr bool badge_dirty = false;
#endif
  const bool image_only = same_preview && (header_dirty || badge_dirty || view == *previous);
  if ((!scene.frame || scene.frame_id) && scene.frame_id == previous_frame &&
      previous && view == *previous)
    return present_frame();
  if (!previous || view.rotation != previous->rotation) {
    if (esp_lcd_panel_io_tx_param(io, 0x36, &size.madctl, 1) != ESP_OK)
      return false;
  }
  const auto image = fit(scene.screen == Screen::Library
                             ? Rect{1, 1, size.width - 2, size.height - 49}
                             : viewport(size),
                         scene.frame);
#if PIKOO_HAS_CAMERA || PIKOO_HAS_SD
  const bool library = scene.screen == Screen::Library;

  const PhotoText answer(
      library ? scene.answer : std::string_view{}, size.width,
      size.height - (!landscape(size) && scene.buttons.size() > 3 ? 92 : 46),
      8);
#endif
  int64_t rendering = 0;
  Rect region{0, 0, size.width, size.height};
  if (wave_only)
    region = {0, size.height / 2 - WaveRadius, size.width, 2 * WaveRadius};
  else if (image_only)
    region = viewport(size);
  else if (previous && scene.frame_id && previous_frame == scene.frame_id &&
           transfer_only(*previous, view))
    region = transfer_panel(size);
  else if (previous && photo_rail_only(*previous, view, previous_frame, scene.frame_id))
    region = {228, 0, 92, size.height};
  else if (previous && previous->rotation == angle &&
           previous_frame == scene.frame_id &&
           previous->screen == view.screen && landscape(size) &&
           (view.screen == Screen::Preview || view.screen == Screen::Picture) &&
           !sample && !previous->sample)
    region = {228, 0, 92, size.height};
  if (header_dirty) {
    constexpr int width = 92;
    constexpr int lines = strip_bytes / (width * sizeof(uint16_t));
    static_assert(lines > 0);
    for (int top = 0; top < 26; top += lines) {
      const int n = std::min(lines, 26 - top);
      const auto slice = esp_timer_get_time();
      for (int j = 0; j < n; ++j)
        for (int x = 0; x < width; ++x)
          strip[j * width + x] = __builtin_bswap16(
              header({size.width - width + x, top + j}, size, view));
      rendering += esp_timer_get_time() - slice;
      if (!send_pixels(size, {size.width - width, top, width, n}, scene))
        return false;
    }
  }
#if PIKOO_LIVE_VIDEO
  if (badge_dirty) {
    constexpr auto r=SnapshotBadge;
    constexpr int lines=strip_bytes/(r.width*sizeof(uint16_t));
    static_assert(lines>0);
    for (int top=0;top<r.height;top+=lines) {
      const int n=std::min(lines,r.height-top);
      const auto slice=esp_timer_get_time();
      for (int j=0;j<n;++j)
        for (int x=0;x<r.width;++x)
          strip[j*r.width+x]=__builtin_bswap16(controls({r.x+x,r.y+top+j},size,view));
      rendering+=esp_timer_get_time()-slice;
      if (!send_pixels(size,{r.x,r.y+top,r.width,n},scene)) return false;
    }
  }
#endif
  // The frame behind a status-only update has already passed its DMA fence.
  if (image_only && previous_frame==scene.frame_id) region.height=0;
  const int end = region.y + region.height;
  const int batch = image_only ? int(strip_bytes / (region.width * sizeof(uint16_t))) : rows;
  for (int y = region.y; y < end; y += batch) {
    const int count = std::min(batch, end - y);
    const auto slice = esp_timer_get_time();
    if (image_only) {
      preview_rows(strip, scene.frame, size, y, count);
    } else {
      for (int j = 0; j < count; ++j)
        for (int x = 0; x < region.width; ++x)
          strip[j * region.width + x] = __builtin_bswap16(
              artwork({x + region.x, y + j}, size, view, scene.frame, image,
                      sample, scene.tiles, scene.setup_code));
    }
#if PIKOO_HAS_CAMERA || PIKOO_HAS_SD
    if (library)
      answer.draw(strip, size.width, y, count, __builtin_bswap16(White));
#endif
    rendering += esp_timer_get_time() - slice;
    if (!send_pixels(size, {region.x, y, region.width, count}, scene))
      return false;
  }
  // A frame producer may overwrite the same buffer with its next image.
  previous = view;
  previous_frame = scene.frame_id;
  previous_qvga = qvga;
  render_us = rendering;
  transfer_us = esp_timer_get_time() - started;
  return present_frame();
}

void show_demo(Screen screen) {
  demo_mode = screen;
  demo_until = esp_timer_get_time() + 15 * 1000 * 1000;
}

Screen demo() {
  return esp_timer_get_time() < demo_until.load() ? demo_mode.load() : Screen::Status;
}

int rotation() { return angle; }
bool screen_visible() { return transfer_healthy() && !suspended && light.visible(); }
} // namespace lcd147

void display_frame(const pikoo::eyes::Pose &, const char *status) {
  lcd147::draw({"PIKOO", status, false});
}
void display_sample() { lcd147::show_demo(lcd147::Screen::Preview); }
void display_enable(bool on) {
  std::lock_guard<std::mutex> lock(light_mutex);
  enabled = on;
  if (!on && !light.blank()) panel_fault = true;
}
esp_err_t set_brightness(int percent) {
  std::lock_guard<std::mutex> lock(light_mutex);
  saved = false;
  if (!enabled || percent < 0 || percent > 100)
    return ESP_ERR_INVALID_ARG;
  if (!light.brightness(effective(percent)))
    return ESP_FAIL;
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
