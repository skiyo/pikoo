// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#include "camera_companion.hpp"
#include "camera_plugin.hpp"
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
  using pikoo::camera_companion::PhotoFlow;
  using pikoo::camera_companion::PhotoStage;
  PhotoFlow flow;
  Policy policy;
  policy.standby();
  assert(flow.capture(0, 100));
  auto first = flow.photo();
  policy.pause_for_photo();
  assert(microphone(policy.phase(), false, true, true) == Microphone::Off);
  assert(!flow.send(first, 101));
  assert(!flow.review(first + 1, 102));
  assert(flow.review(first, 200));
  assert(flow.capture(first, 300)); // Retake before confirmation.
  auto current = flow.photo();
  assert(current != first);
  assert(flow.review(current, 400));
  assert(!flow.send(first, 401));
  assert(flow.send(current, 402));
  auto failed = flow.request();
  assert(!flow.send(current, 403)); // A queued second confirmation is ignored.
  assert(flow.complete(failed, false, 404));
  assert(flow.stage() == PhotoStage::Review && flow.photo() == current);
  assert(flow.send(current, 500));
  assert(!flow.complete(failed, true, 501)); // Late failure/reply from the prior request.
  auto cancelled = flow.request();
  flow.clear();
  assert(!flow.complete(cancelled, true, 502));
  assert(flow.capture(0, 503));
  assert(flow.review(flow.photo(), 600));
  assert(!flow.send(flow.photo(), 30600)); // Review expires at 30 seconds.
  flow.clear();
  assert(flow.capture(0, 30601) && flow.review(flow.photo(), 30700));
  assert(flow.send(flow.photo(), 30800));
  assert(flow.complete(flow.request(), true, 30900));
  assert(flow.stage() == PhotoStage::Answer);
  assert(microphone(policy.phase(), false, true, true) == Microphone::Off);
  flow.clear();
  policy.listen(31000);
  assert(microphone(policy.phase(), false, true, true) == Microphone::Live);
}

void simulate_shutter() {
  const auto *button_driver = find_driver("button");
  const auto *rgb_driver = find_driver("rgb");
  assert(button_driver && rgb_driver && pikoo::hardware::ShutterButton);
  const bool fixture = pikoo::hardware::ButtonPin.gpio >= 0;
  assert(std::string_view(button_driver->driver) == (fixture ? "gpio" : "tca9555"));
  assert(std::string_view(rgb_driver->driver) == "ws2812");

  pikoo::hardware::CameraPlugin camera(find_driver("camera"));
  assert(camera.state() == PluginState::Unavailable);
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
  microphone_frame();
  connection.prompt_pending = false;
  connection.prompt_played = true;
  assert(policy.tick(6500, connection) == Action::Greet);
  assert(policy.tick(7000, connection) == Action::None);
  microphone_frame();
  assert(uploaded_frames == 0);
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
  assert(policy.live_ready() == Action::Listen);
  policy.connect(60000, Prompt::Ringback);
  assert(policy.live_ready() == Action::PlayConnected);
  connection = {false, false, false, true, true, true, true};
  assert(policy.tick(60300, connection) == Action::Offline);
  assert(mic(true) == Microphone::Off);

  policy.connect(61000, Prompt::Ringback);
  assert(policy.live_ready() == Action::PlayConnected);
  connection.prompt_played = true;
  assert(policy.tick(61200, connection) == Action::Greet);
  assert(policy.tick(71200, connection) == Action::Offline);
  assert(mic(true) == Microphone::Off);
  policy.retire(72000);
  assert(policy.tick(82000, connection) == Action::Standby);
  connection.network_down = true;
  policy.retire(83000);
  assert(policy.tick(83001, connection) == Action::Standby);

  camera.initialize([](const auto &driver) {
    return std::string_view(driver.driver) == "ov5xxx" &&
           std::string_view(driver.model) == "ov5640";
  });
  assert(camera.state() == PluginState::Ready);
  assert(camera.state(false) == PluginState::Disabled);
  assert(!policy.shutter(camera.state() == PluginState::Ready).unavailable);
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
