// SPDX-License-Identifier: Apache-2.0
// Hardware-free replay uses the firmware mailbox and trace, including wraparound.
#include "../plugins/interaction/session_trace.hpp"
#include "../platform/esp32/main/task_health.hpp"
#include "../platform/esp32/main/connection_fault.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace pikoo::diagnostic;
int main() {
  using pikoo::connection_reason;
  assert(!strcmp(connection_reason(0, 0, {}), "websocket_error"));
  assert(!strcmp(connection_reason(403, 0, {}), "authentication"));
  assert(!strcmp(connection_reason(0, 407, {}), "authentication"));
  assert(!strcmp(connection_reason(429, 0, {}), "rate_limit"));
  assert(!strcmp(connection_reason(0, 429, {}), "rate_limit"));
  assert(!strcmp(connection_reason(0, 0, {"resolve", -1, "dns_error"}), "dns_error"));
  assert(!strcmp(connection_reason(0, 200, {"service_tls", -1, "tls_error"}), "tls_error"));
  static_assert(!auto_dial(true, 0) && !auto_dial(true, 2));
  static_assert(!auto_dial(true, 3) && !auto_dial(false, 0));
  TaskHealth tasks;
  tasks.playback.beat(UINT32_MAX - 20u);
  assert(!tasks.playback.late(20, 50));
  assert(tasks.playback.late(40, 50));
  tasks.processing.beat(5000);
  assert(!strcmp(tasks.voice_stall(5000), "capture_stall"));
  for (uint64_t i = 0; i < 500; ++i) {
    tasks.capture.park();
    assert(!tasks.capture.late(5000 + i * 3600000, 2000));
    tasks.capture.beat(5000 + i * 3600000);
    assert(tasks.capture.late(7001 + i * 3600000, 2000));
  }
  tasks.capture.beat(5000);
  assert(!strcmp(tasks.voice_stall(5000), "playback_stall"));
  Trace trace;
  Inbox inbox;
  inbox.post({Source::Keyword, 1, 100});
  assert(!inbox.take(2, 150, false));
  inbox.post({Source::Keyword, 2, 100});
  assert(!inbox.take(2, 120, true));
  assert(!inbox.take(2, 130, false));
  inbox.post({Source::USB, 3, 100});
  assert(!inbox.take(3, 851, false));
  for (unsigned i = 1; i <= 200; ++i) {
    const uint64_t t = i * 1000;
    inbox.post({Source::Keyword, i, t, .92f, .02f});
    inbox.post({Source::K1, i, t + 5, 0, 0, 1000});
    auto w = inbox.take(i, t + 10, false);
    assert(w.source == Source::K1 && w.duration == 1000 && !inbox.pending());
    trace.begin(w);
    trace.phase(t + 20, "connected_cue");
    trace.finish(t + 30, "speaker_write", 0);
    trace.finish(t + 40, "remote_close", 1000);
    auto last = trace.latest();
    assert(last.session == i && !strcmp(last.reason, "speaker_write") && !last.close);
  }
  unsigned n = 0;
  uint64_t previous = 0;
  trace.dump([&](const Entry &e) {
    assert(e.at > previous);
    previous = e.at;
    ++n;
  });
  assert(n == 64);
  puts("PASS: 200 event races, first failure, expiry and 64-entry trace");
}
