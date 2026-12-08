// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#include "audio-v1.1/interaction.hpp"
#include <cassert>

using board::round::Inactivity;
using board::round::Microphone;
using board::round::Phase;
using board::round::microphone;

int main() {
  static_assert(microphone(Phase::Standby, false, true, true) == Microphone::LocalWake);
  static_assert(microphone(Phase::Standby, true, true, true) == Microphone::Off);
  static_assert(microphone(Phase::Standby, false, false, false) == Microphone::Off);
  static_assert(microphone(Phase::Connecting, false, true, true) == Microphone::Off);
  static_assert(microphone(Phase::Greeting, false, true, true) == Microphone::Off);
  static_assert(microphone(Phase::Chat, false, true, false) == Microphone::Off);
  static_assert(microphone(Phase::Chat, false, true, true) == Microphone::Live);
  static_assert(microphone(Phase::Farewell, false, true, true) == Microphone::Off);

  Inactivity quiet;
  quiet.start(100);
  assert(!quiet.due(30099, 0, false, false, false));
  assert(quiet.due(30100, 0, false, false, false));
  assert(!quiet.due(30100, 0, false, false, true));
  assert(quiet.due(33100, 0, false, false, true));

  Inactivity ongoing;
  ongoing.start(100);
  assert(!ongoing.due(28000, 27000, false, false, false));
  assert(!ongoing.due(56000, 54000, false, false, false));
  assert(!ongoing.due(83000, 82000, false, false, false));
  assert(!ongoing.due(118000, 82000, true, false, false));
  assert(!ongoing.due(152000, 82000, false, true, false));
  assert(!ongoing.due(181999, 82000, false, false, false));
  assert(ongoing.due(182000, 82000, false, false, false));
}
