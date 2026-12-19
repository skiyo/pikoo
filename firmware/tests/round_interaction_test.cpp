// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#include "camera_companion.hpp"
#include "camera_plugin.hpp"
#include "ov5640.hpp"
#include "../platform/esp32/drivers/preview_dma.h"
#include "photo_flow.hpp"
#include "task_health.hpp"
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

void test_preview_validation() {
  using namespace pikoo::camera;
  static_assert(PIKOO_PREVIEW_RING_BYTES == 8192);
  assert(preview_ring_fits(56 * 1024, 16 * 1024));
  assert(!preview_ring_fits(56 * 1024 - 1, 32 * 1024));
  assert(!preview_ring_fits(96 * 1024, 16 * 1024 - 1));
  for (size_t i = 0; i < size_t(Reject::None); ++i) {
    assert(RejectNames[i][0]);
    for (size_t j = 0; j < i; ++j)
      assert(std::string(RejectNames[i]) != RejectNames[j]);
  }
  std::vector<uint8_t> sensor(PreviewJpegBytes);
  sensor[0] = 0xff;
  sensor[1] = 0xd8;
  sensor[sensor.size()-2] = 0xff;
  sensor.back() = 0xd9;
  // Only the envelope passes here. The decoder must also validate the frame.
  assert(valid_jpeg(sensor.data(), sensor.size(), PreviewJpegBytes));
  assert(!valid_jpeg(nullptr, sensor.size(), PreviewJpegBytes));
  assert(!valid_jpeg(sensor.data(), 1, PreviewJpegBytes));
  assert(!valid_jpeg(sensor.data(), sensor.size()-1, PreviewJpegBytes));
  assert(!valid_jpeg(sensor.data(), sensor.size()+1, PreviewJpegBytes));
  sensor.front() = 0;
  assert(!valid_jpeg(sensor.data(), sensor.size(), PreviewJpegBytes));
  std::vector<uint8_t> frame{0xff, 0xd8, 0xff, 0xe0, 0, 4, 0, 1, 0xff, 0xff,
                             0xc0, 0, 11, 8, 0, 176, 0, 240, 1, 1, 0x11, 0, 0xff, 0xd9};
  auto accepts = [&](size_t w, size_t h) {
    return preview_source(frame.data(), frame.size(), w, h);
  };
  // The configured HQVGA preset is retained by esp32-camera. Its actual
  // JPEG must have the programmed panel dimensions, even on the first frame.
  assert(!accepts(240, 176));
  frame[15] = 168;
  assert(!accepts(240, 176));
  frame[17] = 224;
  assert(accepts(240, 176) && !accepts(320, 240));
  assert(!accepts(240, 168) && !accepts(224, 168));
  frame[15] = 240;
  frame[16] = 1;
  frame[17] = 64;
  assert(accepts(320, 240) && !accepts(240, 176));
  frame[14] = 3; frame[15] = 0; frame[16] = 4; frame[17] = 0;
  assert(!accepts(240, 176) && !accepts(1024, 768));
  frame[14] = 0; frame[15] = 168; frame[16] = 0; frame[17] = 224;
  assert(accepts(240, 176));
  for (auto bad : {0, 1, 3, 255}) {
    frame[5] = bad;
    assert(!accepts(240, 176));
  }
  frame[5] = 4;
  frame[10] = 0xda;
  assert(!accepts(240, 176));
  constexpr auto native = preview_layout(240, 176);
  constexpr auto recovery = preview_layout(320, 240);
  static_assert(native.accepts(224, 168, PreviewBytes));
  static_assert(!native.accepts(240, 176, PreviewBytes));
  static_assert(!native.accepts(224, 168, PreviewBytes-2));
  static_assert(!native.accepts(224, 168, PreviewBytes+2));
  static_assert(recovery.accepts(320, 240, 153600));
  static_assert(!native.accepts(320, 240, recovery.bytes()));
  static_assert(!recovery.accepts(320, 240, native.bytes()));
  static_assert(!preview_layout(640, 480).accepts(0, 0, 0));
}

void test_sensor_preview_size() {
  struct Sensor {
    int (*set_reg)(Sensor *, int, int, int);
    int (*get_reg)(Sensor *, int, int);
    int width = 240, height = 176, write_error = 0, stale = 0;
  } sensor{
      [](Sensor *s, int reg, int mask, int value) {
        assert((reg == 0x3808 || reg == 0x380a) && mask == 0xffff);
        if (reg == s->write_error) return -1;
        (reg == 0x3808 ? s->width : s->height) = value;
        return 0;
      },
      [](Sensor *s, int reg, int mask) {
        assert((reg == 0x3808 || reg == 0x380a) && mask == 0xffff);
        if (reg == s->stale) return reg == 0x3808 ? 240 : 176;
        return reg == 0x3808 ? s->width : s->height;
      }};
  using pikoo::camera::set_ov5640_preview_size;
  assert(set_ov5640_preview_size(sensor));
  assert(sensor.width == 224 && sensor.height == 168);
  for (auto reg : {0x3808, 0x380a}) {
    sensor.write_error = reg;
    assert(!set_ov5640_preview_size(sensor));
    sensor.write_error = 0;
    sensor.stale = reg;
    assert(!set_ov5640_preview_size(sensor));
    sensor.stale = 0;
    assert(set_ov5640_preview_size(sensor));
  }
  sensor.set_reg = nullptr;
  assert(!set_ov5640_preview_size(sensor));
}

void test_sensor_orientation() {
  struct Sensor {
    int (*set_hmirror)(Sensor *, int);
    int (*get_reg)(Sensor *, int, int);
    int requested = -1, reported = 0, result = 0;
  } sensor{
      [](Sensor *s, int enabled) { s->requested = enabled; return s->result; },
      [](Sensor *s, int reg, int mask) {
        assert(reg == 0x3821 && mask == 0x06);
        return s->reported;
      }};
  using pikoo::camera::set_ov5640_hmirror;
  assert(set_ov5640_hmirror(sensor, false) && sensor.requested == 0);
  assert(!set_ov5640_hmirror(sensor, true)); // Stale register despite driver success.
  sensor.reported = 6;
  assert(set_ov5640_hmirror(sensor, true) && sensor.requested == 1);
  sensor.result = -1;
  assert(!set_ov5640_hmirror(sensor, true));
  sensor.result = 0;
  sensor.reported = -1;
  assert(!set_ov5640_hmirror(sensor, true));
  sensor.get_reg = nullptr;
  assert(!set_ov5640_hmirror(sensor, false));
}

void simulate_photo() {
  using namespace pikoo::camera_companion;
  using Event = pikoo::ThreeKeys::Event;
  static_assert(camera_action(PhotoStage::Capture, false, true) == PhotoAction::None);
  for (auto stage : {PhotoStage::Idle, PhotoStage::Preview, PhotoStage::Capture,
                     PhotoStage::Review, PhotoStage::Sending, PhotoStage::Answer}) {
    assert(camera_action(stage, false, false) == PhotoAction::None);
    assert(camera_action(stage, true, true) ==
           (stage == PhotoStage::Idle ? PhotoAction::Open : PhotoAction::Cancel));
    assert(camera_action(stage, false, true) ==
           (stage == PhotoStage::Review ? PhotoAction::Send :
            stage == PhotoStage::Preview ? PhotoAction::Shutter : PhotoAction::None));
  }
  pikoo::camera::PreviewSchedule preview;
  assert(preview.wait_ms(0) == 25);
  for (uint64_t at = 0; at < 29900; at += 67) {
    assert(preview.due(at));
    preview.decoded(at);
    assert(!preview.due(at + 66) && preview.due(at + 67));
    assert(preview.wait_ms(at + 20) == 47);
    assert(preview.wait_ms(at + 80) == 1);
  }
  // The native driver blocks for VSYNC. A stall or a rejected JPEG must
  // never turn early wake-up into an unbounded retry loop.
  for (uint64_t at = 30000; at < 31000; at += 66) {
    preview.decoded(at, true);
    assert(!preview.due(at + 51) && preview.due(at + 52));
    assert(preview.wait_ms(at + 28) == 24 && preview.wait_ms(at + 84) == 1);
  }
  assert(!preview.restart_after_drop(31100, false));
  assert(!preview.due(31166) && preview.due(31167));
  preview.idle();
  preview.open_failed(30000);
  assert(!preview.recovery() && !preview.due(30399) && preview.due(30400));
  preview.open_failed(30400);
  assert(preview.recovery());
  assert(!preview.due(31199) && preview.due(31200));
  preview.open_failed(31200);
  assert(!preview.due(1000000));
  preview.idle();
  assert(preview.due(32000) && !preview.recovery());
  preview.open_failed(32000);
  preview.decoded(32400);
  assert(!preview.retrying() && !preview.recovery());
  assert(preview.restart_after_drop(36500, true) && preview.recovery());
  preview.decoded(36900);
  assert(preview.recovery() && !preview.retrying());
  preview.idle();
  for (uint64_t at = 32000; at < 132000; at += 300) {
    assert(preview.due(at));
    assert(!preview.restart_after_drop(at, false));
    assert(!preview.due(at + 66) && preview.due(at + 67));
    assert(!preview.restart_after_drop(at + 67, false));
    assert(!preview.retrying());
    preview.decoded(at + 134);
  }
  assert(!preview.restart_after_drop(140000, false));
  assert(!preview.restart_after_drop(140100, false));
  assert(preview.restart_after_drop(140200, false));
  assert(preview.retrying() && !preview.due(140599) && preview.due(140600));
  assert(preview.restart_after_drop(141000, true));
  assert(preview.retrying() && !preview.due(141799) && preview.due(141800));
  assert(preview.restart_after_drop(142000, true));
  assert(!preview.retrying() && !preview.due(150000));
  preview.idle();
  assert(preview.due(150001) && !preview.retrying());
  assert(!confirmation_ready(0, 1000));
  for (unsigned mask = 0; mask < 16; ++mask)
    assert(review_evidence(mask & 1, mask & 2, mask & 4, 15, mask & 8 ? 15 : 16) ==
           (mask == 15));
  pikoo::ThreeKeys keys;
  uint64_t time = 0;
  auto sample = [&](unsigned mask, unsigned step = 5) {
    return keys.update(mask & 1, mask & 2, mask & 4, time += step);
  };
  auto up = [&] {
    assert(sample(0).event == Event::None);
    return sample(0, 25);
  };
  for (int i = 0; i < 500; ++i) {
    keys.reset();
    for (int n = 0; n < 25; ++n) assert(sample(1, 50).event == Event::None);
    assert(up().event == Event::None && keys.idle());
    for (unsigned key : {1u, 2u, 4u}) {
      assert(sample(key, 50).shutter_down == (key == 4));
      assert(sample(0).event == Event::None);
      assert(!sample(key).shutter_down);
      for (int n = 3; n < 200; ++n) assert(sample(key).event == Event::None);
      auto hold = sample(key);
      assert(hold.event == (key == 1 ? Event::Voice : key == 2 ? Event::Camera : Event::None));
      assert(sample(key, 50).event == Event::None);
      auto release = up();
      assert(release.released == key && release.event == Event::None && release.duration >= 1000);
      assert(!sample(key).pressed);
      assert(sample(key, 30).pressed == key);
      auto short_press = up();
      assert(short_press.released == key && short_press.duration == 35);
      assert(short_press.event == (key == 4 ? Event::Shutter : Event::None));
      sample(key);
      sample(key, 30);
      sample(key | (key == 4 ? 1 : 4));
      for (int n = 0; n < 25; ++n) assert(sample(key, 50).event == Event::None);
      assert(up().event == Event::None);
      sample(key);
      sample(key, 30);
      assert(sample(key, 101).event == Event::None);
      assert(up().event == Event::None);
    }
  }
  for (unsigned first : {1u, 2u, 3u}) {
    keys.reset();
    for (int n=0; n<70; ++n) assert(sample(3,50).event == Event::None);
    up();
    assert(sample(first).event == Event::None);
    if (first != 3) assert(sample(3,50).event == Event::None);
    for (int n=0; n<59; ++n) assert(sample(3,50).event == Event::None);
    assert(sample(3,50).event == Event::Setup);
    for (int n=0; n<20; ++n) assert(sample(3,50).event == Event::None);
    assert(sample(1).event == Event::None && up().event == Event::None);
  }
  for (unsigned interrupted : {0u,1u,2u,4u,7u,3u}) {
    sample(3);
    sample(interrupted, interrupted == 3 ? 101 : 5);
    for (int n=0; n<70; ++n) assert(sample(3,50).event == Event::None);
    assert(up().event == Event::None);
  }
  for(int n=0;n<8;++n)sample(1,50);
  for(int n=0;n<70;++n)assert(sample(3,50).event==Event::None);
  assert(up().event == Event::None);
  PhotoFlow flow;
  assert(!flow.capture(0, 100));
  flow.preview(100);
  assert(!flow.preview_stalled(6099, false));
  assert(flow.preview_stalled(6100, false));
  assert(!flow.preview_stalled(10099, false, true));
  assert(flow.preview_stalled(10100, false, true));
  for (uint64_t ms = 6101; ms < 1806101; ms += 100)
    assert(!flow.preview_stalled(ms, true) && !flow.expired(ms));
  assert(flow.capture(0, 1806101));
  assert(flow.review(flow.photo(), 1806102));
  assert(flow.send(flow.photo(), 1806102, 3606102));
  assert(flow.expired(3626102) && !flow.dispatch(3626102));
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
  assert(flow.dispatch(32710) && !flow.dispatch(32711));
  assert(!flow.complete(failed, true, 32711));
  assert(flow.expired(57710));
  assert(flow.complete(flow.request(), true, 57710));
  assert(flow.stage() == PhotoStage::Review);
  assert(flow.send(current, 57750, 87710));
  flow.preview(88000);
  assert(flow.capture(0, 88001) && flow.review(flow.photo(), 88002));
  assert(flow.send(flow.photo(), 88003, 88603));
  auto cancelled = flow.request();
  flow.clear();
  assert(!flow.complete(cancelled, true, 88604));
  flow.preview(89000);
  assert(flow.capture(0, 89001) && flow.review(flow.photo(), 89002));
  assert(flow.send(flow.photo(), 89003, 89603));
  assert(flow.dispatch(89603) && flow.complete(flow.request(), true, 89604));
  assert(flow.stage() == PhotoStage::Answer);
  std::cout << "PASS: 500 three-key cycles, chords, preview, review guard, timeout and stale results\n";
}

void simulate_shutter() {
  const auto *button_driver = find_driver("button");
  const auto *rgb_driver = find_driver("rgb");
  assert(button_driver && rgb_driver && pikoo::hardware::ShutterButton);
  const bool fixture = pikoo::hardware::ButtonPin.gpio >= 0;
  assert(std::string_view(button_driver->driver) == (fixture ? "gpio" : "tca9555"));
  assert(std::string_view(rgb_driver->driver) == "ws2812");

  const auto *sensor = find_driver("camera");
  assert(sensor && std::string_view(sensor->driver) == "ov5640" &&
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
  assert(pikoo::hardware::ButtonPin.line == (fixture ? -1 : 10));
  assert(pikoo::hardware::ConversationPin.line == (fixture ? -1 : 9));
  assert(pikoo::hardware::ShutterPin.line == (fixture ? -1 : 11));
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
  assert(!policy.idle_due(29499, 0, false, false, false));
  assert(policy.idle_due(29500, 0, false, false, false));
  policy.retire(29500);
  assert(mic(true) == Microphone::Off);
  assert(!policy.idle_due(29700, 0, false, false, false));
  connection.speech_drained = false;
  assert(policy.tick(29800, connection) == Action::None);
  connection.speech_drained = true;
  assert(policy.tick(33800, connection) == Action::Standby);
  policy.standby();
  assert(mic(false) == Microphone::LocalWake);

  // An offline wait or interrupted greeting never grants live capture.
  policy.connect(0, Prompt::Ringback);
  connection = {false, false, false, false, true, true, false};
  assert(policy.tick(19999, connection) == Action::Ringback);
  assert(policy.tick(20000, connection) == Action::Offline);
  assert(std::string_view(policy.connect_failure()) == "connect_timeout");
  policy.offline(20000);
  assert(mic(false) == Microphone::Off);
  assert(policy.tick(21800, connection) == Action::Standby);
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

  // With the screen attached, cold boot dialled at 948 ms and HTTP
  // upgraded at 9680 ms. The previous policy dropped it at 15949 ms.
  connection = {true, false, false, false, true, true, true};
  policy.connect(948, Prompt::Ringback);
  assert(policy.connect_deadline() == 20948);
  assert(!policy.websocket_ready(947));
  assert(policy.websocket_ready(9680));
  assert(!policy.websocket_ready(15949));
  assert(policy.tick(15949, connection) == Action::None);
  assert(policy.tick(20947, connection) == Action::None);
  assert(mic(false) == Microphone::Off);
  assert(policy.live_ready(20947) == Action::PlayConnected);
  assert(!policy.connect_deadline());
  assert(!policy.websocket_ready(20947));
  assert(mic(true) == Microphone::Off);

  policy.connect(948, Prompt::Ringback);
  assert(policy.websocket_ready(9680));
  assert(policy.tick(20948, connection) == Action::Offline);
  assert(std::string_view(policy.connect_failure()) == "live_start_timeout");
  assert(policy.live_ready(20948) == Action::Offline);

  // The old headless trace remains valid. No early, late, stale or
  // duplicate socket callback can extend the one setup deadline.
  for (uint64_t opened : {100, 8732, 14967, 15000, 18000, 19999}) {
    policy.connect(100000, Prompt::Ringback);
    assert(!policy.websocket_ready(14967));
    assert(policy.websocket_ready(100000 + opened));
    assert(!policy.websocket_ready(119999));
    assert(policy.connect_deadline() == 120000);
    assert(policy.tick(119999, connection) == Action::None);
    assert(policy.tick(120000, connection) == Action::Offline);
    assert(mic(false) == Microphone::Off);
  }
  policy.connect(0, Prompt::Ringback);
  assert(!policy.websocket_ready(20000));
  assert(policy.live_ready(20001) == Action::Offline);
  for (uint64_t ready : {4000, 10000, 14000, 14100, 14500, 14990, 15001, 19999}) {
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
  assert(policy.live_ready(20000) == Action::Offline);
  policy.connect(0, Prompt::Ringback);
  assert(policy.live_ready(19999) == Action::PlayConnected);
  connection.prompt_pending = true;
  assert(policy.tick(22999, connection) == Action::Offline);
  camera.probe = [] { return PluginState::Ready; };
  assert(std::string_view(camera_state(camera, true, false)) == "ready");
  enabled = false;
  assert(std::string_view(camera_state(camera, true, true)) == "disabled");

  std::cout << "PASS: " << pikoo::hardware::Name
            << " shutter, ringback, greeting gate, inactivity and camera readiness\n";
}

void test_display_progress() {
  PanelRecovery panel;
  for (unsigned i=0;i<500;++i) {
    panel.progress(PanelRecovery::Dma);
    assert(panel.request() && panel.start() && !panel.start());
    panel.finish(false);
    assert(!panel.request() && panel.state==PanelRecovery::Fault);
    assert(panel.request(true) && panel.start());
    panel.finish(true);
    assert(panel.state==PanelRecovery::Restored);
    panel.state=PanelRecovery::Running;
    panel.frame();
    assert(key_backoff(i,true)<=40 && key_backoff(i,false)<=200);
  }
  DisplayWatch watch;
  TaskPulse display;
  for (const auto start : {0ULL, 0xfffffff0ULL}) {
    display.beat(start);
    assert(watch.check(display, start + 2500, false) == DisplayWatch::Current);
    assert(watch.check(display, start + 2501, true) == DisplayWatch::Probe);
    assert(watch.check(display, start + 5000, true) == DisplayWatch::Waiting);
    assert(watch.check(display, start + 5100, false) == DisplayWatch::Waiting);
    display.beat(start + 5201);
    assert(watch.check(display, start + 5200, false) == DisplayWatch::Recovered);
    assert(watch.check(display, start + 8000, false) == DisplayWatch::Probe);
    assert(watch.check(display, start + 8500, false) == DisplayWatch::Stalled);
    // Recovery used to immediately trigger a second stall. Publish a
    // fresh pulse even if the old strip had exhausted its hard deadline.
    display.beat(start + 14999);
    assert(watch.check(display, start + 15000, true) == DisplayWatch::Recovered);
    display.park();
    assert(watch.check(display, start + 60000, false) == DisplayWatch::Current);
    display.beat(start + 60001);
    assert(watch.check(display, start + 63000, true) == DisplayWatch::Probe);
    assert(watch.check(display, start + 68002, true) == DisplayWatch::Stalled);
    display.beat(start + 68005);
    assert(watch.check(display, start + 68005, false) == DisplayWatch::Recovered);
  }
}

int main() {
  test_display_progress();
  test_sensor_preview_size();
  test_sensor_orientation();
  test_preview_validation();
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

  static_assert(Inactivity::QuietMs == 20000);
  Inactivity quiet;
  // A Live stream can remain queued long after speech ends.
  quiet.start(1000);
  for (int ms = 1000; ms < 21000; ms += 10)
    assert(!quiet.due(ms, 0, Inactivity::audible(true, .004f, false), false, false));
  assert(quiet.due(21000, 0, false, false, false) && quiet.age(21000) == 20000);
  assert(Inactivity::audible(true, .004f, true));
  assert(Inactivity::audible(true, .02f, false));
  assert(!Inactivity::audible(false, .03f, true));
  quiet.start(100);
  assert(!quiet.due(20099, 0, false, false, false));
  assert(quiet.due(20100, 0, false, false, false));
  // A transcript in flight gets a bounded grace period, even for background TV.
  assert(!quiet.due(20100, 0, false, false, true));
  assert(!quiet.due(23099, 0, false, false, true));
  assert(quiet.due(23100, 0, false, false, true));

  Inactivity addressed;
  addressed.start(100);
  assert(!addressed.due(20100, 20000, false, false, false));
  assert(!addressed.due(39999, 20000, false, false, false));
  assert(addressed.due(40000, 20000, false, false, false));

  Inactivity ongoing;
  ongoing.start(100);
  for (uint64_t at = 15100; at <= 90100; at += 15000)
    assert(!ongoing.due(at, at - 100, false, false, false));
  assert(!ongoing.due(118000, 90000, true, false, false));
  assert(!ongoing.due(137999, 90000, false, false, false));
  assert(!ongoing.due(152000, 90000, false, true, false));
  assert(!ongoing.due(171999, 90000, false, false, false));
  assert(ongoing.due(172000, 90000, false, false, false));
}
