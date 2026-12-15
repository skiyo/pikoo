// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <string_view>

namespace pikoo::hardware {
struct I2c { int port, sda, scl; };
struct I2s { int port, mclk, bclk, ws, din, dout; };
struct Spi { int port, sck, mosi; };
struct Wire { int gpio, line; bool active_low; };
struct Display { int dc, clock_hz, width, height, rotation; };
struct Panel { int cs, backlight; Wire reset; };
struct LedRing { int gpio, pixels; };
struct Sdmmc { int clk, cmd, d0; };
struct Dvp {
  I2c control;
  int xclk, pclk, vsync, href, xclk_hz, address;
  int data[8];
  Wire power_down, select;
  bool hmirror;
};
struct Driver { const char *instance, *driver, *model; };
struct Default { const char *extension; bool enabled; };
} // namespace pikoo::hardware
