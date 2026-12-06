// Waveshare Audio Board v1.1 onboard WS2812B ring (GPIO38).
#include "board.hpp"
#include "driver/rmt_tx.h"
#include "esp_check.h"

namespace board {
namespace {
rmt_channel_handle_t channel;
rmt_encoder_handle_t encoder;
uint8_t grb[7 * 3]{};
} // namespace
esp_err_t rgb_init() {
  rmt_tx_channel_config_t config{};
  config.gpio_num = GPIO_NUM_38;
  config.clk_src = RMT_CLK_SRC_DEFAULT;
  config.resolution_hz = 20000000;
  config.mem_block_symbols = 64;
  config.trans_queue_depth = 1;
  ESP_RETURN_ON_ERROR(rmt_new_tx_channel(&config, &channel), "rgb", "channel");
  rmt_bytes_encoder_config_t bits{};
  bits.bit0.level0 = bits.bit1.level0 = 1;
  bits.bit0.duration0 = 7;
  bits.bit0.duration1 = 18;
  bits.bit1.duration0 = 14;
  bits.bit1.duration1 = 11;
  bits.flags.msb_first = 1;
  ESP_RETURN_ON_ERROR(rmt_new_bytes_encoder(&bits, &encoder), "rgb", "encoder");
  return rmt_enable(channel);
}

void rgb_frame(uint8_t green, uint8_t blue) {
  if (rmt_tx_wait_all_done(channel, 10) != ESP_OK)
    return;
  for (size_t i = 0; i < sizeof(grb); i += 3) {
    grb[i] = green;
    grb[i + 2] = blue;
  }
  // Idle-low between frames supplies the pixel latch/reset interval.
  const rmt_transmit_config_t frame{};
  rmt_transmit(channel, encoder, grb, sizeof(grb), &frame);
}
} // namespace board
