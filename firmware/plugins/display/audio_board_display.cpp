// Status and aspect-ratio test preview for Waveshare Touch LCD SKU 30499.
#include "board.hpp"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_timer.h"
#include "freertos/semphr.h"
#include "jd9853_init.hpp"
#include "nvs.h"
#include "status_font.hpp"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>

namespace board {
namespace {
constexpr struct {
  int width, height, x_offset;
} panel{172, 320, 34};
constexpr int rows = 16;
constexpr auto mode = LEDC_LOW_SPEED_MODE;
constexpr auto channel = LEDC_CHANNEL_0;
esp_lcd_panel_io_handle_t io;
SemaphoreHandle_t sent;
uint16_t *strip;
std::atomic<int> level{70}, rotation{0};
std::atomic<bool> sample{false}, saved{false};
std::atomic<uint32_t> transfer_us{0};
std::mutex light_mutex;
bool enabled = true;
char displayed[20]{};
int64_t sample_until = 0;
int last_rotation = -1;

bool color_done(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t *,
                void *) {
  BaseType_t task_woken = pdFALSE;
  xSemaphoreGiveFromISR(sent, &task_woken);
  return task_woken == pdTRUE;
}
esp_err_t backlight(int percent) {
  // All callers hold light_mutex, so an immediate update needs no fade service.
  const auto status = ledc_set_duty(mode, channel, percent * 1023 / 100);
  return status == ESP_OK ? ledc_update_duty(mode, channel) : status;
}
esp_err_t address(int y, int height) {
  int x_last = panel.x_offset + panel.width - 1, y_last = y + height - 1;
  uint8_t columns[]{0, uint8_t(panel.x_offset), uint8_t(x_last >> 8),
                    uint8_t(x_last)};
  uint8_t lines[]{uint8_t(y >> 8), uint8_t(y), uint8_t(y_last >> 8),
                  uint8_t(y_last)};
  auto status = esp_lcd_panel_io_tx_param(io, 0x2a, columns, sizeof(columns));
  return status == ESP_OK
             ? esp_lcd_panel_io_tx_param(io, 0x2b, lines, sizeof(lines))
             : status;
}
uint16_t pixel(int x, int y, const char *label, bool show_sample) {
  constexpr int scale = 2;
  if (show_sample && x >= 6 && x < 166 && y >= 80 && y < 200) {
    const int dx = x - 86, dy = y - 140;
    if (dx * dx + dy * dy <= 40 * 40)
      return 0xffe0;
    return y < 140 ? (x < 86 ? 0x07ff : 0x001f) : (x < 86 ? 0xf800 : 0x07e0);
  }
  const auto length =
      std::min<size_t>(strlen(label), panel.width / (6 * scale));
  const int left = (panel.width - int(length) * 6 * scale) / 2;
  const int text_x = x - left, text_y = y - (show_sample ? 231 : 151);
  if (text_x >= 0 && text_x < int(length) * 6 * scale && text_y >= 0 &&
      text_y < 7 * scale) {
    int column = text_x / scale % 6;
    if (column < 5 &&
        (glyph(label[text_x / (6 * scale)])[column] & (1 << (text_y / scale))))
      return 0xffdf;
  }
  return 0x1127;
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
    light.gpio_num = GPIO_NUM_5;
    light.speed_mode = mode;
    light.channel = channel;
    light.timer_sel = LEDC_TIMER_0;
    return ledc_channel_config(&light);
  };
  ESP_RETURN_ON_ERROR(config_backlight(), "display", "backlight");
  ESP_RETURN_ON_ERROR(expander_output(0, false), "display", "panel reset");
  vTaskDelay(pdMS_TO_TICKS(20));
  ESP_RETURN_ON_ERROR(expander_output(0, true), "display", "panel reset");
  vTaskDelay(pdMS_TO_TICKS(50));
  spi_bus_config_t bus{};
  bus.mosi_io_num = GPIO_NUM_9;
  bus.miso_io_num = GPIO_NUM_NC;
  bus.sclk_io_num = GPIO_NUM_4;
  bus.quadwp_io_num = bus.quadhd_io_num = GPIO_NUM_NC;
  bus.max_transfer_sz = panel.width * rows * sizeof(uint16_t);
  ESP_RETURN_ON_ERROR(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO),
                      "display", "SPI bus");
  sent = xSemaphoreCreateBinary();
  strip = static_cast<uint16_t *>(
      heap_caps_malloc(bus.max_transfer_sz, MALLOC_CAP_DMA));
  if (!sent || !strip)
    return ESP_ERR_NO_MEM;
  esp_lcd_panel_io_spi_config_t config{};
  config.cs_gpio_num = GPIO_NUM_3;
  config.dc_gpio_num = GPIO_NUM_7;
  config.pclk_hz = 20 * 1000 * 1000;
  config.trans_queue_depth = 1;
  config.lcd_cmd_bits = config.lcd_param_bits = 8;
  config.on_color_trans_done = color_done;
  ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi(SPI2_HOST, &config, &io),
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

void display_frame(const pikoo::eyes::Pose &, const char *status) {
  const auto started = esp_timer_get_time();
  if (sample.exchange(false))
    sample_until = started + 15 * 1000 * 1000;
  if (!strcmp(status, "LISTENING") || !strcmp(status, "SPEAKING"))
    sample_until = 0;
  const bool preview = started < sample_until;
  const char *label = preview ? "SAMPLE" : status;
  const int angle = rotation;
  if (angle == last_rotation && !strcmp(displayed, label))
    return;
  uint8_t orientation = angle == 180 ? 0xc0 : 0;
  if (esp_lcd_panel_io_tx_param(io, 0x36, &orientation, 1) != ESP_OK)
    return;
  for (int y = 0; y < panel.height; y += rows) {
    for (int j = 0; j < rows; ++j)
      for (int x = 0; x < panel.width; ++x)
        strip[j * panel.width + x] =
            __builtin_bswap16(pixel(x, y + j, label, preview));
    if (address(y, rows) != ESP_OK ||
        esp_lcd_panel_io_tx_color(
            io, 0x2c, strip, panel.width * rows * sizeof(uint16_t)) != ESP_OK)
      return;
    // Do not reuse the DMA buffer before its transaction completes.
    xSemaphoreTake(sent, portMAX_DELAY);
  }
  last_rotation = angle;
  snprintf(displayed, sizeof(displayed), "%s", label);
  transfer_us = esp_timer_get_time() - started;
  std::lock_guard<std::mutex> lock(light_mutex);
  if (enabled)
    backlight(level);
}
void display_sample() { sample = true; }
void display_enable(bool on) {
  std::lock_guard<std::mutex> lock(light_mutex);
  enabled = on;
  backlight(on ? level.load() : 0);
}
esp_err_t set_brightness(int percent) {
  std::lock_guard<std::mutex> lock(light_mutex);
  saved = false;
  if (!enabled || percent < 0 || percent > 100)
    return ESP_ERR_INVALID_ARG;
  auto status = backlight(percent);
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
  if (degrees == 0 || degrees == 180)
    rotation = degrees;
}
float display_fps() { return 0; }
uint32_t display_render_us() { return 0; }
uint32_t display_transfer_us() { return transfer_us; }
} // namespace board
