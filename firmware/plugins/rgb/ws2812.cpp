// WS2812 RGB transport and status effects.
#include "ws2812.hpp"
#include "hardware_profile.hpp"
#include "driver/rmt_tx.h"
#include "esp_check.h"
#include <atomic>
#include <mutex>

namespace board::rgb {
namespace {
rmt_channel_handle_t channel;
bool running = false;
rmt_encoder_handle_t encoder;
std::array<uint8_t, Pixels * 3> grb{};
std::atomic<uint64_t> test_request{0}, feedback_request{0};
std::mutex status_mutex;
Status last_status;
esp_err_t write(const Frame &frame);

bool blends(Effect effect) {
  return effect == Effect::Standby || effect == Effect::Connecting ||
         effect == Effect::Thinking || effect == Effect::Speaking ||
         effect == Effect::Review || effect == Effect::Sending;
}

void blend(LightFrame &target, const LightFrame &from, unsigned elapsed) {
  auto mix = [elapsed](uint16_t prior, uint16_t next) {
    return uint16_t((prior * (100 - elapsed) + next * elapsed + 50) / 100);
  };
  for (unsigned i = 0; i < Pixels; ++i) {
    target[i] = {mix(from[i].r, target[i].r), mix(from[i].g, target[i].g),
                 mix(from[i].b, target[i].b)};
  }
}
} // namespace

esp_err_t init() {
  rmt_tx_channel_config_t config{};
  static_assert(Pixels == pikoo::hardware::Ring.pixels);
  config.gpio_num = static_cast<gpio_num_t>(pikoo::hardware::Ring.gpio);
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
  auto result = rmt_new_bytes_encoder(&bits, &encoder);
  if (result == ESP_OK)
    result = rmt_enable(channel);
  if (result != ESP_OK) {
    if (encoder)
      rmt_del_encoder(encoder);
    rmt_del_channel(channel);
    return result;
  }
  running = true;
  return write({});
}

namespace {
esp_err_t write(const Frame &frame) {
  // The render task is the only writer after init. Idle-low between frames
  // supplies the pixel latch interval; keep the buffer owned until RMT is done.
  if (!running) {
    if (rmt_enable(channel) != ESP_OK) return ESP_FAIL;
    running = true;
  }
  auto result = rmt_tx_wait_all_done(channel, 8);
  if (result != ESP_OK)
    return result;
  for (unsigned i = 0; i < Pixels; ++i) {
    grb[3 * i] = std::min(frame[i].g, MaxChannel);
    grb[3 * i + 1] = std::min(frame[i].r, MaxChannel);
    grb[3 * i + 2] = std::min(frame[i].b, MaxChannel);
  }
  const rmt_transmit_config_t config{};
  result = rmt_transmit(channel, encoder, grb.data(), grb.size(), &config);
  return result == ESP_OK ? rmt_tx_wait_all_done(channel, 8) : result;
}
} // namespace

bool temporary_effect(uint64_t now) {
  return recent(now, test_request.load() >> 8, TestDurationMs) ||
         recent(now, feedback_request.load() >> 2, 540);
}

bool park() {
  if (!running) return true;
  if (status().frame != Frame{} || rmt_tx_wait_all_done(channel, 8) != ESP_OK ||
      rmt_disable(channel) != ESP_OK) return false;
  running = false;
  return true;
}
void tick(Snapshot state, uint64_t now) {
  static Effect previous = Effect::Off;
  static uint64_t entered = 0;
  static LightFrame old_decoration{}, transition_from{};
  static Dither dither;
  static float playback_level = 0;
  static bool was_test = false;

  Status next;
  next.microphone = state.microphone;
  next.preview = state.preview;
  const bool busy = state.connecting || state.microphone || state.speaker > 0.003f ||
                    state.thinking || state.preview || recent(now, state.shutter_at, 240) ||
                    state.photo != PhotoStage::Idle;
  if (!state.enabled || !state.ready || busy)
    test_request = 0;
  if (!state.enabled || !state.ready)
    feedback_request = 0;
  if (const uint64_t request = feedback_request.load()) {
    state.feedback = static_cast<Feedback>(request & 3);
    state.feedback_at = request >> 2;
  }

  const uint64_t request = test_request.load();
  const uint64_t started = request >> 8;
  next.test = recent(now, started, TestDurationMs);
  next.effect = choose(state, now);
  if (next.test) {
    const auto requested = static_cast<Effect>(request & 255);
    const auto elapsed = now - started;
    state = test_state(requested, started, elapsed);
    next.effect = requested == Effect::Colors ? Effect::Colors : choose(state, now);
  }

  if (next.effect != previous || next.test != was_test) {
    transition_from = next.test == was_test && blends(previous)
                          ? old_decoration : LightFrame{};
    previous = next.effect;
    entered = now;
    was_test = next.test;
  }
  if (next.effect == Effect::Speaking) {
    playback_level += (state.speaker - playback_level) * 0.38f;
    state.speaker = playback_level;
  } else {
    playback_level = 0;
  }

  const uint64_t elapsed = now - entered;
  auto rendered = decoration(state, next.effect, now,
                             next.effect == Effect::Colors ? now - started : elapsed);
  if (elapsed < 100 && blends(next.effect))
    blend(rendered, transition_from, elapsed);
  old_decoration = rendered;
  indicate(rendered, state, next.effect, now);
  const auto pixels = dither.next(rendered);

  const auto prior = status();
  next.writes = prior.writes;
  next.errors = prior.errors;
  next.frame = prior.frame;
  if (pixels != prior.frame) {
    if (write(pixels) == ESP_OK) {
      next.frame = pixels;
      ++next.writes;
    } else {
      ++next.errors;
    }
  }
  std::lock_guard<std::mutex> lock(status_mutex);
  last_status = next;
}

void notify(Feedback feedback, uint64_t now) {
  feedback_request = (now << 2) | static_cast<unsigned>(feedback);
}

bool test(std::string_view effect, uint64_t now) {
  const auto found = std::find(EffectNames.begin(), EffectNames.end(), effect);
  if (found == EffectNames.end())
    return false;
  const unsigned index = found - EffectNames.begin();
  test_request = index ? (now << 8) | index : 0;
  return true;
}

Status status() {
  std::lock_guard<std::mutex> lock(status_mutex);
  return last_status;
}
} // namespace board::rgb
