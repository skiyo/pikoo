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
  live.start(1, false, 16000, true);
  live.receive(start_event, latency);
  auto muted_input = [&] {
    return microphone(policy.phase(), false, true, state.live_ready) != Microphone::Live;
  };
  assert(muted_input());
  const auto cue_end = latency + 930;
  assert(policy.tick(cue_end - 1, state) == Action::None);
  state.prompt_pending = false;
  state.prompt_played = mode != Case::CueFailed;
  state.network_down = mode == Case::RemoteClose;
  const auto action = policy.tick(cue_end, state);
  if (mode == Case::CueFailed || state.network_down) {
    assert(action == Action::Offline && muted_input());
    policy.offline(cue_end);
    assert(policy.tick(cue_end+1800, state) == Action::Standby);
    return;
  }
  assert(action == Action::Listen && muted_input() && !announcements);
  policy.listen(cue_end);
  Opening prompt;
  prompt.arm(1, cue_end);
  assert(!muted_input());
  for (unsigned dt = 0; dt <= 20000; dt += 10) {
    const auto at = cue_end+dt;
    if (dt == 1000 && mode == Case::Healthy) prompt.cancel(Opening::Skip::Input);
    if (dt == 100 && mode != Case::Healthy) prompt.speech(1, at, 384, true);
    if (prompt.poll(1, at, false)) {
      assert(dt == Opening::DelayMs && mode != Case::Healthy);
      assert(live.announce(false, false, true) == (mode != Case::SendFailed));
      if (mode != Case::SendFailed) assert(prompt.claim(1,at));
    }
    assert(policy.idle_due(at, 0, false, false, false) == (dt == 20000));
    assert(!muted_input() && !failure);
  }
  assert(announcements == (mode == Case::Healthy ? 0u : 1u));
  policy.retire(cue_end+20000);
  assert(muted_input() && trace.latest().wake.source == trigger);
}
// Reuse the *same* instances. A delayed completion from the preceding
// session must not retire a chunk in the new one, even with the same ID.
void repeated_sessions() {
  Policy policy;
  Inbox inbox;
  Trace trace;
  Playback playback;
  Playback::Chunk old;
  FamilyStore store([](const std::string &) { return true; });
  unsigned greetings = 0;
  uint64_t t = 0;
  LiveAgent live(store, {
    [&](const std::string &s) {
      if (text(parse(s).get(), "type") == "session.commentary.append") ++greetings;
      return true;
    }, [&](unsigned rate) {
      assert(playback.set_sample_rate(rate));
      assert(policy.live_ready(t + 1000) == Action::PlayConnected);
    }, [](const std::string &) {}, [](int) { assert(false); }});
  AgentConfig config;
  config.live.url = "wss://fixture.invalid/live";
  config.live.model = "fixture";
  live.configure(config);
  policy.standby();
  for (uint32_t epoch = 1; epoch <= 200; ++epoch) {
    t += 10000;
    inbox.post({Source::Keyword, epoch - 1, t});
    inbox.post({Source::K1, epoch, t});
    auto wake = inbox.take(epoch, t + 1, false);
    assert(wake && !inbox.pending());
    trace.begin(wake);
    policy.connect(t, Prompt::Ringback);
    live.start(t + 10, false, 16000, false);
    live.receive(start_event, t + 1000);
    ConnectionState state{false, true, false, true, true, true, true};
    assert(policy.tick(t + 1930, state) == Action::Listen);
    assert(!greetings);
    policy.listen(t + 1930);
    int16_t pcm[160]{700};
    assert(playback.append("local", pcm, 160));
    Playback::Chunk current;
    assert(playback.take(current));
    if (epoch > 1) playback.drained(old);
    assert(playback.in_flight() == 160);
    assert(policy.tick(t + 2950, state) == Action::None);
    playback.drained(current);
    state.speech_drained = !playback.in_flight();
    assert(policy.tick(t + 3000, state) == Action::None);
    assert(microphone(policy.phase(), false, true, true) == Microphone::Live);
    assert(playback.append("local", pcm, 160) && playback.take(old));
    trace.finish(t + 3500, "manual_exit");
    live.reset();
    playback.reset();
    policy.standby();
    assert(trace.latest().session == epoch && !playback.in_flight());
    assert(microphone(policy.phase(), false, true, false) == Microphone::LocalWake);
  }
}
} // namespace
int main() {
  repeated_sessions();
  std::cout << "PASS: 200 simulated wake, chat and exit cycles with delayed completions\n";
  for (unsigned mask = 0; mask < 4; ++mask)
    for (auto latency : {4000u, 14990u, 19999u}) {
      for (unsigned i = 0; i < 10; ++i)
        simulate(mask & 1, mask & 2, Source::K1, latency,
                 i < 5 ? Case::Healthy : Case::Slow);
      for (auto mode : {Case::Missing, Case::SendFailed, Case::CueFailed, Case::RemoteClose})
        simulate(mask & 1, mask & 2, Source::K1, latency, mode);
    }
  std::cout << "PASS: 120 simulated K1 connections, 48 cue, prompt and disconnect cases\n";
}
