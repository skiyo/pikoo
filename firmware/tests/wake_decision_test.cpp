// SPDX-License-Identifier: Apache-2.0
#include "pikoo/wake_decision.hpp"
#include <cassert>
#include <cmath>
int main() {
  constexpr float threshold = 679.0f / 768;
  pikoo::WakeDecision<3> builtin;
  assert(!builtin.feed(226.0f / 256, threshold));
  assert(!builtin.feed(226.0f / 256, threshold));
  assert(!builtin.feed(226.0f / 256, threshold));
  assert(builtin.feed(227.0f / 256, threshold));
  assert(builtin.score() == threshold);
  builtin.reset();
  assert(!builtin.feed(0, threshold));
  assert(builtin.score() == 0);
  pikoo::WakeDecision<5> custom;
  float ring[5]{};
  for (unsigned i = 0; i < 1000; ++i) {
    const float p = static_cast<float>((i * 37) % 256) / 255;
    ring[i % 5] = p;
    float expected = 0;
    for (float value : ring) expected += value;
    expected = i >= 4 ? expected / 5 : 0;
    bool hit = custom.feed(p, .9f);
    assert(custom.score() == expected);
    assert(hit == (i >= 4 && expected >= .9f));
  }
}
