#pragma once
#include "esp_err.h"
#include "pikoo_eyes.hpp"

namespace board {
esp_err_t display_init();
void display_enable(bool enabled);
void display_sample();
void display_frame(const pikoo::eyes::Pose &pose, const char *label);
esp_err_t set_brightness(int percent);
int brightness();
bool brightness_saved();
float display_fps();
void display_rotation(int degrees);
uint32_t display_render_us();
uint32_t display_transfer_us();
}
