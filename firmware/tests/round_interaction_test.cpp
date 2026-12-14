// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#include "camera_companion.hpp"
#include "camera_plugin.hpp"
#include "ov5xxx.hpp"
#include "photo_flow.hpp"
#include "hardware_profile.hpp"
#include "pikoo_button.hpp"
#include <cassert>
#include <iostream>
#include <vector>

using pikoo::camera_companion::Action;
using pikoo::camera_companion::ConnectionState;
using pikoo::camera_companion::Inactivity;
using pikoo::camera_companion::Policy;
using pikoo::camera_companion::Prompt;
using pikoo::hardware::find_driver;
using pikoo::PluginState;
using pikoo::camera_companion::Microphone;
using pikoo::camera_companion::Phase;
using pikoo::camera_companion::microphone;

void simulate_photo() {
  using namespace pikoo::camera_companion;
  using B = pikoo::Button;
  static_assert(camera_action(PhotoStage::Capture, false, true) == PhotoAction::None);
  static_assert(camera_action(PhotoStage::Idle, false, false) == PhotoAction::Hint);
  static_assert(camera_action(PhotoStage::Review, true, true) == PhotoAction::Retake);
  static_assert(camera_action(PhotoStage::Preview, false, false) == PhotoAction::None);
  static_assert(camera_action(PhotoStage::Sending, false, false) == PhotoAction::Cancel);
  static_assert(camera_action(PhotoStage::Answer, false, false) == PhotoAction::Open);
  static_assert(camera_action(PhotoStage::Answer, true, false) == PhotoAction::Cancel);
  pikoo::camera::PreviewSchedule preview;
  for (uint64_t at = 0; at < 30000; at += 200) {
    assert(preview.due(at));
    preview.decoded(at);
    assert(!preview.due(at + 199));
  }
  preview.failed(30000);
  assert(!preview.due(30399) && preview.due(30400));
  preview.failed(30400);
  assert(!preview.due(31199) && preview.due(31200));
  preview.failed(31200);
  assert(!preview.due(1000000));
  preview.idle();
  assert(preview.due(32000));
  assert(!confirmation_ready(0, 1000));
  for (unsigned mask = 0; mask < 16; ++mask)
    assert(review_evidence(mask & 1, mask & 2, mask & 4, 15, mask & 8 ? 15 : 16) ==
           (mask == 15));
  for (unsigned i = 0; i < 100; ++i) {
    pikoo::KeyPair keys;
    keys.update(false, false, 30);
    const bool voice = i & 1;
    const bool hold = i & 2;
    auto down = keys.update(!voice, voice, 50);
    assert(voice ? down.voice_down : down.camera_down);
    keys.update(false, false, 54); // mechanical bounce
    assert(!keys.update(!voice, voice, 57).camera_down);
    auto stable = keys.update(!voice, voice, 90);
    assert(!stable.camera && !stable.voice);
    auto end = 1057 + (hold ? int(i) : -int(i + 1));
    auto held = keys.update(!voice, voice, end);
    auto up = keys.update(false, false, end + (hold ? 1 : 0));
    assert(voice ? up.voice_up : up.camera_up);
    auto click = keys.update(false, false, end + 36);
    assert((voice ? held.voice : held.camera) == (hold ? B::Hold : B::None));
    assert((voice ? click.voice : click.camera) == (hold ? B::None : B::Press));
    assert(voice ? !held.camera && !click.camera : !held.voice && !click.voice);
  }
  pikoo::KeyPair keys;
  keys.update(false, false, 30);
  keys.update(false, true, 40);
  keys.update(false, true, 70);
  keys.reset(75); // Missing a sample cannot synthesize a release.
  assert(!keys.update(false, true, 80).voice);
  assert(!keys.update(false, false, 85).voice);
  assert(!keys.update(false, false, 115).voice);
  keys = {};
  keys.update(false, false, 30);
  keys.update(true, false, 100);
  keys.update(true, false, 130);
  keys.update(true, true, 160);
  keys.update(false, true, 200);
  assert(!keys.update(false, true, 226).camera);
  assert(keys.update(false, true, 1160).voice == B::Hold);
  keys.update(false, false, 1200);
  assert(!keys.update(false, false, 1230).voice);
  for (unsigned delay = 1; delay < 25; ++delay) {
    pikoo::KeyPair pair;
    pair.update(false, false, 30);
    pair.update(true, true, 60);
    pair.update(true, true, 90);
    pair.update(false, false, 90 + delay);
    for (uint64_t t = 91 + delay; t < 150; ++t) {
      const auto ev = pair.update(false, false, t);
      assert(!ev.camera && !ev.voice);
    }
  }
  PhotoFlow flow;
  assert(!flow.capture(0, 100));
  flow.preview(100);
  assert(!flow.capture(0, 30100));
  flow.preview(30200);
  assert(flow.capture(0, 30300));
  const auto first = flow.photo();
  assert(!flow.review(first + 1, 30301));
  assert(flow.review(first, 30400));
  assert(!flow.send(first, 0, 31000));
  assert(!flow.send(first, 30500, 31099));
  assert(camera_action(flow.stage(), false, confirmation_ready(30500, 31099)) == PhotoAction::None);
  flow.preview(31100);
  assert(flow.capture(0, 31200));
  const auto current = flow.photo();
  assert(current != first && flow.review(current, 31300));
  assert(!flow.send(first, 31400, 32000));
  assert(flow.send(current, 31400, 32000));
  auto failed = flow.request();
  assert(!flow.send(current, 31400, 32001));
  assert(flow.complete(failed, false, 32100));
  assert(!flow.send(current, 32110, 32709));
  assert(flow.send(current, 32110, 32710));
  assert(!flow.complete(failed, true, 32711));
  assert(flow.expired(57710));
  assert(flow.complete(flow.request(), true, 57710));
  assert(flow.stage() == PhotoStage::Review);
  assert(!flow.send(current, 57750, 87710));
  flow.preview(88000);
  assert(flow.capture(0, 88001) && flow.review(flow.photo(), 88002));
  assert(flow.send(flow.photo(), 88003, 88603));
  auto cancelled = flow.request();
  flow.clear();
  assert(!flow.complete(cancelled, true, 88604));
  flow.preview(89000);
  assert(flow.capture(0, 89001) && flow.review(flow.photo(), 89002));
  assert(flow.send(flow.photo(), 89003, 89603));
  assert(flow.complete(flow.request(), true, 89604));
  assert(flow.stage() == PhotoStage::Answer);
  std::cout << "PASS: 100 button gestures, chords, preview, review guard, timeout and stale results\n";
}

void simulate_shutter() {
  const auto *button_driver = find_driver("button");
  const auto *rgb_driver = find_driver("rgb");
  assert(button_driver && rgb_driver && pikoo::hardware::ShutterButton);
  const bool fixture = pikoo::hardware::ButtonPin.gpio >= 0;
  assert(std::string_view(button_driver->driver) == (fixture ? "gpio" : "tca9555"));
  assert(std::string_view(rgb_driver->driver) == "ws2812");

  const auto *sensor = find_driver("camera");
  assert(sensor && std::string_view(sensor->driver) == "ov5xxx" &&
         std::string_view(sensor->model) == "ov5640");
  std::atomic<bool> enabled{true};
  pikoo::Plugin camera{"camera", true, enabled, [] { return PluginState::Unavailable; }};
  using pikoo::plugins::camera_state;
  assert(std::string_view(camera_state(camera, true, false)) == "unavailable");
  assert(std::string_view(camera_state(camera, true, true)) == "not_probed");
  assert(std::string_view(camera_state(camera, false, true)) == "unavailable");

  Policy policy;
  policy.standby();
  const auto mic = [&](bool live) { return microphone(policy.phase(), false, true, live); };
  assert(mic(false) == Microphone::LocalWake);
  pikoo::Button button(pikoo::hardware::ShutterButton);
  assert(button.update(true, 100) == pikoo::Button::None);
  assert(button.update(true, 126) == pikoo::Button::None);
  assert(button.update(false, 160) == pikoo::Button::None);
  assert(button.update(false, 186) == pikoo::Button::Press);
  assert(pikoo::hardware::ButtonPin.line == (fixture ? -1 : 9));
  assert(pikoo::hardware::ConversationPin.line == (fixture ? -1 : 10));
  assert(bool(find_driver("conversation_button")) == !fixture);

  policy.connect(186, Prompt::Ringback);
  ConnectionState connection{true, false, false, false, false, true, true};
  assert(mic(false) == Microphone::Off);
  // The socket can open while a local ring is still playing.
  assert(policy.tick(200, connection) == Action::OpenLive);
  connection.opening = true;
  connection.prompt_pending = false;
  assert(policy.tick(5185, connection) == Action::None);
  assert(policy.tick(5186, connection) == Action::Ringback);
  assert(policy.tick(5187, connection) == Action::None);
  assert(policy.live_ready(5187) == Action::PlayConnected);
  assert(policy.live_ready(5187) == Action::None);
  connection.live_ready = true;
  connection.prompt_pending = true;
  assert(policy.tick(6000, connection) == Action::None);
  assert(mic(true) == Microphone::Off);
  unsigned uploaded_frames = 0;
  auto microphone_frame = [&] { uploaded_frames += mic(connection.live_ready) == Microphone::Live; };
  microphone_frame();
  connection.prompt_pending = false;
  connection.prompt_played = true;
  assert(policy.tick(6500, connection) == Action::Greet);
  assert(policy.tick(7000, connection) == Action::None);
  microphone_frame();
  assert(uploaded_frames == 0);
  policy.first_speech(7100);
  connection.speech_drained = true;
  assert(policy.tick(9500, connection) == Action::Listen);
  policy.listen(9500);
  assert(mic(true) == Microphone::Live);
  microphone_frame();
  assert(uploaded_frames == 1);
  assert(!policy.idle_due(39499, 0, false, false, false));
  assert(policy.idle_due(39500, 0, false, false, false));
  policy.retire(39500);
  assert(mic(true) == Microphone::Off);
  connection.speech_drained = false;
  assert(policy.tick(39800, connection) == Action::None);
  connection.speech_drained = true;
  assert(policy.tick(40800, connection) == Action::Standby);
  policy.standby();
  assert(mic(false) == Microphone::LocalWake);

  // An offline wait or interrupted greeting never grants live capture.
  policy.connect(41000, Prompt::Ringback);
  connection = {false, false, false, false, true, true, false};
  assert(policy.tick(55999, connection) == Action::Ringback);
  assert(policy.tick(56000, connection) == Action::Offline);
  policy.offline(56000);
  assert(mic(false) == Microphone::Off);
  assert(policy.tick(57800, connection) == Action::Standby);
  policy.standby();
  policy.connect(58000, Prompt::None);
  connection = {true, false, false, false, false, true, true};
  assert(policy.tick(58100, connection) == Action::None);
  connection.prompt_pending = false;
  assert(policy.tick(59000, connection) == Action::OpenLive);
  assert(policy.live_ready(59000) == Action::Listen);
  policy.connect(60000, Prompt::Ringback);
  assert(policy.live_ready(60000) == Action::PlayConnected);
  connection = {false, false, false, true, true, true, true};
  assert(policy.tick(60300, connection) == Action::Offline);
  assert(mic(true) == Microphone::Off);

  policy.connect(61000, Prompt::Ringback);
  assert(policy.live_ready(61000) == Action::PlayConnected);
  connection.prompt_played = true;
  assert(policy.tick(61200, connection) == Action::Greet);
  assert(policy.tick(71200, connection) == Action::Offline);
  assert(mic(true) == Microphone::Off);
  policy.retire(72000);
  assert(policy.tick(82000, connection) == Action::Standby);
  connection.network_down = true;
  policy.retire(83000);
  assert(policy.tick(83001, connection) == Action::Standby);

  // Reproduce the unplugged Audio Board trace. At 14.967 s the socket
  // upgraded, with only 33 ms left for the Live response.
  policy.connect(0, Prompt::Ringback);
  connection = {true, false, false, false, true, true, true};
  policy.websocket_ready(14967);
  assert(policy.tick(15060, connection) == Action::None);
  assert(mic(false) == Microphone::Off);
  assert(policy.live_ready(16544) == Action::PlayConnected);
  assert(mic(true) == Microphone::Off);
  policy.connect(0, Prompt::Ringback);
  policy.websocket_ready(14967);
  policy.websocket_ready(18000); // duplicate cannot restart the timer
  assert(policy.tick(19966, connection) == Action::None);
  assert(policy.tick(19967, connection) == Action::Offline);
  policy.connect(0, Prompt::Ringback);
  policy.websocket_ready(100);
  policy.websocket_ready(14000);
  assert(policy.tick(15000, connection) == Action::Offline);
  policy.connect(0, Prompt::Ringback);
  policy.websocket_ready(15000);
  assert(policy.live_ready(15001) == Action::Offline);
  policy.connect(100000, Prompt::Ringback);
  policy.websocket_ready(14967); // previous session
  policy.websocket_ready(114999);
  assert(policy.live_ready(119998) == Action::PlayConnected);

  for (uint64_t ready : {4000, 10000, 14000, 14100, 14500, 14990}) {
    policy.connect(0, Prompt::Ringback);
    connection = {true, false, false, true, true, true, true};
    assert(policy.live_ready(ready) == Action::PlayConnected);
    assert(policy.tick(ready + 900, connection) == Action::None);
    connection.prompt_pending = false;
    connection.prompt_played = true;
    const auto greet = ready + 930;
    assert(policy.tick(greet, connection) == Action::Greet);
    connection.speech_drained = true;
    assert(policy.tick(greet + 9998, connection) == Action::None);
    policy.first_speech(greet + 9999);
    connection.speech_drained = false;
    assert(policy.tick(greet + 10000, connection) == Action::None);
    policy.first_speech(greet + 19000); // cannot extend drain forever
    assert(policy.tick(greet + 19999, connection) == Action::Offline);
    assert(mic(true) == Microphone::Off);
  }
  policy.connect(0, Prompt::Ringback);
  assert(policy.live_ready(4000) == Action::PlayConnected);
  assert(policy.first_speech(4100));
  assert(!policy.first_speech(4300));
  assert(policy.tick(4930, connection) == Action::Greet);
  assert(policy.received() && mic(true) == Microphone::Off);
  assert(policy.tick(14099, connection) == Action::None);
  assert(policy.tick(14100, connection) == Action::Offline);
  policy.connect(0, Prompt::Ringback);
  assert(!policy.received());
  assert(policy.live_ready(15000) == Action::Offline);
  policy.connect(0, Prompt::Ringback);
  assert(policy.live_ready(14999) == Action::PlayConnected);
  connection.prompt_pending = true;
  assert(policy.tick(17999, connection) == Action::Offline);
  camera.probe = [] { return PluginState::Ready; };
  assert(std::string_view(camera_state(camera, true, false)) == "ready");
  enabled = false;
  assert(std::string_view(camera_state(camera, true, true)) == "disabled");

  std::cout << "PASS: " << pikoo::hardware::Name
            << " shutter, ringback, greeting gate, inactivity and camera readiness\n";
}

int main() {
  simulate_shutter();
  simulate_photo();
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
