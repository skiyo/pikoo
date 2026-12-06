#include "ring.hpp"
#include <cassert>

using namespace board::rgb;

static Frame rounded(const LightFrame &light) {
  Frame pixels;
  for (unsigned i = 0; i < Pixels; ++i) {
    const auto convert = [](uint16_t value) {
      return uint8_t((value + Substeps / 2) / Substeps);
    };
    pixels[i] = {convert(light[i].r), convert(light[i].g), convert(light[i].b)};
  }
  return pixels;
}

static Frame frame(const Snapshot &state, uint64_t now, uint64_t elapsed = 0) {
  const auto effect = choose(state, now);
  auto pixels = decoration(state, effect, now, elapsed);
  indicate(pixels, state, effect, now);
  return rounded(pixels);
}

static void count(const Frame &frame, unsigned greens, unsigned whites) {
  unsigned actual_greens = 0, actual_whites = 0;
  for (const auto &pixel : frame) {
    actual_greens += pixel.g > pixel.r && pixel.g > pixel.b;
    actual_whites += pixel.r >= 8 && pixel.r == pixel.g && pixel.r == pixel.b;
    assert(pixel.r <= MaxChannel && pixel.g <= MaxChannel && pixel.b <= MaxChannel);
  }
  assert(greens == actual_greens);
  assert(whites == actual_whites);
}

int main() {
  Snapshot state;
  state.enabled = state.ready = state.screen_visible = true;
  assert(choose(state, 1000) == Effect::Standby);
  const auto warm_min = frame(state, 1000);
  const auto warm_max = frame(state, 3400, 2400);
  assert(warm_min[0].r < warm_max[0].r && warm_max[0].r == 15);
  assert(warm_max[0].r > warm_max[0].g && warm_max[0].g > warm_max[0].b);
  assert(frame(state, 5800, 4800) == warm_min);

  state.screen_visible = false;
  assert(frame(state, 1000) == Frame{});
  state.connecting = true;
  assert(choose(state, 1000) == Effect::Connecting);
  state.connecting = false;
  state.microphone = true;
  count(frame(state, 2400), Pixels, 0); // No silence gap at the breath trough.
  state.speaker = 0.5f;
  assert(choose(state, 2450) == Effect::Speaking);
  count(frame(state, 2450), 2, 0);
  state.microphone = false;
  count(frame(state, 2470), 0, 0); // No delayed microphone indicator.
  state.speaker = 0;
  state.thinking = true;
  assert(choose(state, 2470) == Effect::Thinking);
  state.thinking = false;

  state.preview = state.microphone = true;
  count(frame(state, 2500), 2, 2);
  state.preview = state.microphone = false;
  state.photo = PhotoStage::Review;
  assert(choose(state, 3000) == Effect::Review);
  state.shutter_at = 3000;
  count(frame(state, 3120), 0, Pixels);
  assert(choose(state, 3240) == Effect::Review);
  state.photo = PhotoStage::Sending;
  for (unsigned elapsed = 0; elapsed < 2600; ++elapsed)
    count(frame(state, 3500, elapsed), 0, 0);
  state.photo = PhotoStage::Review;
  state.feedback_at = 3800;
  state.feedback = Feedback::Failure;
  assert(frame(state, 3890)[0].r > 0);
  assert(frame(state, 4070) == Frame{});
  assert(frame(state, 4250)[0].r > 0);
  assert(choose(state, 4340) == Effect::Review);
  state.feedback = Feedback::Mute;
  assert(choose(state, 4000) == Effect::Mute);
  assert(choose(state, 4250) == Effect::Review);

  state.enabled = false;
  state.preview = state.microphone = true;
  assert(frame(state, 4000) == Frame{});
  const auto diagnostic = test_state(Effect::Preview, 5000, 200);
  count(frame(diagnostic, 5200), 2, 2);
  for (unsigned i = 0; i < Pixels; ++i) {
    const auto test = rounded(decoration(diagnostic, Effect::Colors, 0,
                                         2570 + 340 * i));
    count(test, 0, 1);
    assert(test[i].r == 31);
  }

  Dither dither;
  LightFrame low;
  low.fill({4 * Substeps + Substeps / 4, 2 * Substeps, MaxChannel * Substeps});
  std::array<unsigned, Pixels> red_total{};
  for (unsigned step = 0; step < Substeps; ++step) {
    const auto pixels = dither.next(low);
    unsigned extra = 0;
    for (unsigned i = 0; i < Pixels; ++i) {
      assert(pixels[i].r == 4 || pixels[i].r == 5);
      assert(pixels[i].g == 2 && pixels[i].b == MaxChannel);
      red_total[i] += pixels[i].r;
      extra += pixels[i].r - 4;
    }
    assert(extra == 1 || extra == 2);
  }
  for (const auto total : red_total)
    assert(total == 4 * Substeps + Substeps / 4);
  assert(dither.next({}) == Frame{});
}
