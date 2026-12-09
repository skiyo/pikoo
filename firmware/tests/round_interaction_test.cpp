// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#include "camera_companion.hpp"
#include "camera_plugin.hpp"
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

void simulate_shutter() {
  const auto *button_driver = find_driver("button");
  const auto *rgb_driver = find_driver("rgb");
  assert(button_driver && rgb_driver && pikoo::hardware::ShutterButton);
  const bool fixture = pikoo::hardware::ButtonPin.gpio >= 0;
  assert(std::string_view(button_driver->driver) == (fixture ? "gpio" : "tca9555"));
  assert(std::string_view(rgb_driver->driver) == "ws2812");

  pikoo::hardware::CameraPlugin camera(find_driver("camera"));
  assert(camera.state() == (fixture ? PluginState::Unavailable : PluginState::Absent));
  camera.initialize([](const auto &) { return false; });
  assert(camera.state() != PluginState::Ready);

  Policy policy;
  policy.standby();
  const auto mic = [&](bool live) { return microphone(policy.phase(), false, true, live); };
  assert(mic(false) == Microphone::LocalWake);
  pikoo::Button button(pikoo::hardware::ShutterButton);
  assert(button.update(true, 100) == pikoo::Button::None);
  assert(button.update(true, 126) == pikoo::Button::None);
  assert(button.update(false, 160) == pikoo::Button::None);
  assert(button.update(false, 186) == pikoo::Button::Press);
  auto shutter = policy.shutter(camera.state() == PluginState::Ready);
  assert(shutter.connect && shutter.unavailable);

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
  assert(policy.live_ready() == Action::PlayConnected);
  assert(policy.live_ready() == Action::None);
  connection.live_ready = true;
  connection.prompt_pending = true;
  assert(policy.tick(6000, connection) == Action::None);
  assert(mic(true) == Microphone::Off);
  unsigned uploaded_frames = 0;
  auto microphone_frame = [&] { uploaded_frames += mic(connection.live_ready) == Microphone::Live; };
  std::vector<Prompt> clips;
  microphone_frame();
  assert(pikoo::camera_companion::play_prompt(Prompt::Connected, [&](Prompt clip) {
    clips.push_back(clip);
    microphone_frame();
    return true;
  }, microphone_frame));
  assert((clips == std::vector<Prompt>{Prompt::Connected, Prompt::Hello}));
  assert(uploaded_frames == 0);
  connection.prompt_pending = false;
  connection.prompt_played = true;
  assert(policy.tick(9500, connection) == Action::Listen);
  policy.listen(9500);
  assert(mic(true) == Microphone::Live);
  microphone_frame();
  assert(uploaded_frames == 1);
  assert(!policy.idle_due(39499, 0, false, false, false));
  assert(policy.idle_due(39500, 0, false, false, false));
  policy.retire(39500, true);
  assert(mic(true) == Microphone::Off);
  assert(policy.tick(39749, connection) == Action::None);
  assert(policy.tick(39750, connection) == Action::CloseLive);
  policy.closed();
  connection.prompt_pending = true;
  assert(policy.tick(39800, connection) == Action::None);
  connection.prompt_pending = false;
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
  policy.connect(58000, Prompt::Awake);
  connection = {true, false, false, false, false, true, true};
  assert(policy.tick(58100, connection) == Action::None);
  connection.prompt_pending = false;
  assert(policy.tick(59000, connection) == Action::OpenLive);
  assert(policy.live_ready() == Action::Listen);
  policy.connect(60000, Prompt::Ringback);
  assert(policy.live_ready() == Action::PlayConnected);
  assert(!pikoo::camera_companion::play_prompt(Prompt::Connected,
      [](Prompt clip) { return clip != Prompt::Hello; }, [] {}));
  connection = {false, false, false, true, true, true, true};
  assert(policy.tick(60300, connection) == Action::Offline);
  assert(mic(true) == Microphone::Off);

  camera.initialize([](const auto &driver) {
    return std::string_view(driver.driver) == "ov5xxx" &&
           std::string_view(driver.model) == "ov5640";
  });
  assert(camera.state() == (fixture ? PluginState::Ready : PluginState::Absent));
  if (fixture)
    assert(camera.state(false) == PluginState::Disabled);
  assert(policy.shutter(camera.state() == PluginState::Ready).unavailable == !fixture);
  std::cout << "PASS: " << pikoo::hardware::Name
            << " shutter, ringback, greeting gate, inactivity and camera readiness\n";
}

int main() {
  simulate_shutter();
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
