#pragma once
#include "driver/gpio.h"
#include "esp_err.h"
#include "pikoo_eyes.hpp"
namespace board {
constexpr const char *Name = PIKOO_BOARD_NAME;
#if PIKOO_DUALEYE
constexpr gpio_num_t Button = GPIO_NUM_0, Amp = GPIO_NUM_9;
#endif
#if PIKOO_AUDIO_BOARD
esp_err_t expander_init();
esp_err_t expander_output(uint8_t bit, bool level);
bool user_button_down();
esp_err_t touch_init();
bool touch_read(uint16_t &x, uint16_t &y);
#endif
constexpr gpio_num_t Sda = GPIO_NUM_11, Scl = GPIO_NUM_10;
constexpr gpio_num_t Mclk = GPIO_NUM_12, Bclk = GPIO_NUM_13, Ws = GPIO_NUM_14;
constexpr gpio_num_t Din = GPIO_NUM_15, Dout = GPIO_NUM_16;
#if PIKOO_HAS_RGB
esp_err_t rgb_init();
void rgb_frame(uint8_t green, uint8_t blue);
#endif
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
