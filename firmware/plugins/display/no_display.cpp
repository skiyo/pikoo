#include "display.hpp"

namespace board {
esp_err_t display_init() { return ESP_ERR_NOT_SUPPORTED; }
void display_enable(bool) {}
void display_sample() {}
void display_frame(const pikoo::eyes::Pose &, const char *) {}
esp_err_t set_brightness(int) { return ESP_ERR_NOT_SUPPORTED; }
int brightness() { return 0; }
bool brightness_saved() { return false; }
float display_fps() { return 0; }
void display_rotation(int) {}
uint32_t display_render_us() { return 0; }
uint32_t display_transfer_us() { return 0; }
} // namespace board
