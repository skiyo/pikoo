// SPDX-License-Identifier: Apache-2.0
#include "display.hpp"
#include "hardware_profile.hpp"
#include "lcd147.hpp"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_heap_caps.h"
#include "esp_rom_crc.h"
#include "esp_timer.h"
#include "ov5xxx.hpp"
#include "nvs_flash.h"
#include <cstdio>
#include <cstring>

namespace {
using namespace pikoo::hardware;
namespace lcd = board::lcd147;

namespace camera = pikoo::camera;
bool display_ready = false, camera_ready = false;
uint32_t sequence = 0;

void screen(const char *title, lcd::Frame frame = {}) {
  if (display_ready)
    lcd::draw({"PIKOO", title, false, usb_serial_jtag_is_connected(),
               frame ? lcd::Screen::Preview : lcd::Screen::Status, frame});
}

void status() {
  std::printf("diag: board=%s camera_diagnostic=1\n", Name);
  std::printf("PIKOO_CAMERA idle display=%d psram_free=%zu network=off\n",
              display_ready, heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

bool capture_photo() {
  if (!camera_ready)
    return false;
  screen("CAMERA PROBE");
  const uint32_t id = ++sequence;
  const auto deadline = esp_timer_get_time() + 18000000;
  camera::snap(id);
  camera::Capture result;
  while (esp_timer_get_time() < deadline) {
    result = camera::take();
    if (result.id == id)
      break;
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  camera::cancel();
  if (!result.image) {
    std::printf("PIKOO_CAMERA error=%s shot=%lu\n", camera::error(),
                static_cast<unsigned long>(id));
    screen("CAMERA FRAME ERROR");
    return false;
  }
  const auto &photo = *result.image;
  const auto crc = esp_rom_crc32_le(0, photo.jpeg.get(), photo.bytes);
  screen("LIVE CAMERA FRAME", {photo.pixels.get(), photo.width, photo.height,
                               photo.width});
  std::printf("PIKOO_CAMERA jpeg=ok shot=%lu width=%u height=%u bytes=%zu "
              "crc=%08lx display=%d\n", static_cast<unsigned long>(id),
              photo.jpeg_width, photo.jpeg_height, photo.bytes,
              static_cast<unsigned long>(crc), display_ready);
  return true;
}

void bench() {
  unsigned succeeded = 0;
  for (unsigned i = 0; i < 20; ++i) {
    if (capture_photo())
      ++succeeded;
    std::fflush(stdout);
    vTaskDelay(pdMS_TO_TICKS(100));
  }
  std::printf("PIKOO_CAMERA bench=%u/20\n", succeeded);
}
} // namespace

extern "C" void app_main() {
  usb_serial_jtag_driver_config_t usb{};
  usb.tx_buffer_size = 2048;
  usb.rx_buffer_size = 256;
  ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&usb));
  usb_serial_jtag_vfs_use_driver();
  const auto nvs_status = nvs_flash_init();
  if (nvs_status != ESP_OK)
    std::printf("PIKOO_CAMERA nvs=%s\n", esp_err_to_name(nvs_status));
  display_ready = board::display_init() == ESP_OK;
  if (display_ready)
    board::display_rotation(90);
  camera_ready = camera::start();
  screen("CAMERA USB TEST");
  status();
  char command[32]{};
  size_t used = 0;
  bool overflow = false;
  while (true) {
    uint8_t byte{};
    if (usb_serial_jtag_read_bytes(&byte, 1, pdMS_TO_TICKS(50)) != 1)
      continue;
    if (byte != '\r' && byte != '\n') {
      if (used < sizeof(command) - 1)
        command[used++] = byte;
      else
        overflow = true;
      continue;
    }
    command[used] = 0;
    if (!overflow && std::strcmp(command, "status") == 0)
      status();
    else if (!overflow && std::strcmp(command, "camera snap") == 0)
      capture_photo();
    else if (!overflow && std::strcmp(command, "camera bench") == 0)
      bench();
    used = 0;
    overflow = false;
    std::fflush(stdout);
  }
}
