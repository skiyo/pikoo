// SPDX-License-Identifier: Apache-2.0
// No microphones, GPIO, network, or pictures. Exercise the shipping
// session, plugin and playback policies with deterministic service events.
#include "plugin_host.hpp"
#include "pikoo_core.hpp"
#include "plugins/interaction/camera_companion.hpp"
#include "plugins/interaction/session_trace.hpp"
#include <cassert>
#include <iostream>

using namespace pikoo;
using namespace pikoo::camera_companion;
using namespace pikoo::diagnostic;

namespace {
enum class Case { Healthy, Missing, Slow, SendFailed, CueFailed, RemoteClose };
constexpr auto start_event = R"({"type":"session.started","session":{"audio":{"format":{"type":"audio/pcm","rate":16000}}}})";
void simulate(bool display, bool camera, Source trigger, unsigned latency, Case mode) {
  Policy policy;
  Trace trace;
  trace.begin({trigger, 1, 0});
  policy.connect(0, Prompt::Ringback);
  FamilyStore store([](const std::string &){ return true; });
  BackendAgent backend(store, [](HttpRequest){}, [](auto, auto){});
  sim::PluginHost plugins(backend);
  ConnectionState state{true, false, false, false, true, true, true};
  unsigned announcements = 0;
  bool failure = false;
  LiveAgent live(store, {
      [&](const std::string &s) {
        if (text(parse(s).get(), "type") == "session.commentary.append") {
          ++announcements;
          if (mode == Case::SendFailed) return false;
        }
        return true;
      },
      [&](unsigned) {
        state.live_ready = true;
        assert(policy.live_ready(latency) == Action::PlayConnected);
      }, [](const std::string &){}, [&](int) { failure = state.network_down = true; }});
  AgentConfig config;
  config.live.url = "wss://fixture.invalid/live";
  config.live.model = "fixture";
  config.plugins.push_back({"display", display});
  config.plugins.push_back({"camera", camera});
  assert(plugins.configure(config, &live));
  auto tools = json(backend.tools().schemas().get());
  assert((tools.find("camera_control") != std::string::npos) == (display && camera));
  live.configure(config);
  live.start(1, false, 16000, display && camera);
  live.receive(start_event, latency);
  auto muted_input = [&] {
    return microphone(policy.phase(), false, true, state.live_ready) != Microphone::Live;
  };
  assert(muted_input());
  const auto cue_end = latency + 930;
  assert(policy.tick(cue_end - 1, state) == Action::None);
  state.prompt_pending = false;
  state.prompt_played = mode != Case::CueFailed;
  auto action = policy.tick(cue_end, state);
  if (mode != Case::CueFailed) {
    assert(action == Action::Greet && muted_input());
    const bool announced = live.announce(false);
    assert(announced == (mode != Case::SendFailed) && announcements == 1);
    if (mode == Case::RemoteClose) state.network_down = true;
    if (mode == Case::Healthy || mode == Case::Slow) {
      const auto first = cue_end + (mode == Case::Slow ? 9800 : 100);
      assert(policy.tick(first, state) == Action::None);
      policy.first_speech(first);
      Playback playback;
      assert(playback.set_sample_rate(16000));
      int16_t sample[320]{512};
      assert(playback.append("test", sample, 320));
      Playback::Chunk chunk;
      assert(playback.take(chunk));
      assert(playback.in_flight() == 320 && muted_input());
      playback.drained(chunk);
      state.speech_drained = playback.in_flight() == 0;
      assert(policy.tick(first + 1000, state) == Action::Listen);
      policy.listen(first + 1000);
      assert(!muted_input() && !failure);
      playback.reset();
      playback.drained(chunk);
      assert(!playback.in_flight());
      policy.standby();
      assert(muted_input());
      return;
    }
    action = policy.tick(cue_end + (mode == Case::Missing ? 10000 : 1), state);
  }
  assert(action == Action::Offline && muted_input());
  policy.offline(cue_end + 10000);
  assert(policy.tick(cue_end + 11800, state) == Action::Standby);
  policy.standby();
  assert(muted_input() && trace.latest().wake.source == trigger);
}
} // namespace
int main() {
  for (unsigned mask = 0; mask < 4; ++mask)
    for (auto source : {Source::Power, Source::Keyword, Source::K2}) {
      for (unsigned i = 0; i < 10; ++i)
        simulate(mask & 1, mask & 2, source, i % 2 ? 14990 : 4000,
                 i < 5 ? Case::Healthy : Case::Slow);
      for (auto mode : {Case::Missing, Case::SendFailed, Case::CueFailed, Case::RemoteClose})
        simulate(mask & 1, mask & 2, source, 4000, mode);
    }
  std::cout << "PASS: 120 simulated round connections, 48 failure scenarios\n";
}
