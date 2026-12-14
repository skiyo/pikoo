// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#include "pikoo_agent.hpp"
#include "plugin_host.hpp"
#include "pikoo_backend.hpp"
#include "pikoo_core.hpp"
#include "pikoo_eyes.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <iostream>
#include <openssl/evp.h>
#include <string>
#include <sys/resource.h>
#include <thread>
#include <vector>

namespace {
using Clock = std::chrono::steady_clock;
constexpr unsigned Rate = pikoo::LiveAgent::Rate;
constexpr unsigned FrameMs = 40;
constexpr unsigned FrameSamples = Rate * FrameMs / 1000;
using namespace std::chrono_literals;
constexpr char Started[] =
    R"({"type":"session.started","session":{"audio":{"format":{"type":"audio/pcm","rate":16000}}}})";

std::string frame() {
  std::array<int16_t, FrameSamples> pcm;
  pcm.fill(31);
  std::string encoded(4 * ((sizeof(pcm) + 2) / 3) + 1, '\0');
  const int bytes = EVP_EncodeBlock(
      reinterpret_cast<unsigned char *>(encoded.data()),
      reinterpret_cast<const unsigned char *>(pcm.data()), sizeof(pcm));
  encoded.resize(bytes);
  return R"({"type":"session.output_audio.delta","delta":")" + encoded + "\"}";
}

struct Sink {
  pikoo::Playback queue;
  pikoo::Playback::Chunk chunk;
  size_t offset = 0, drained = 0, peak = 0;
  unsigned underruns = 0;
  uint64_t first = 0;
  bool working = false;
  void write(const std::string &audio) {
    assert(audio.size() % 4 == 0 &&
           audio.size() <= 4 * ((FrameSamples * 2 + 2) / 3));
    std::array<int16_t, FrameSamples + 2> pcm{};
    int bytes = EVP_DecodeBlock(
        reinterpret_cast<unsigned char *>(pcm.data()),
        reinterpret_cast<const unsigned char *>(audio.data()), audio.size());
    assert(bytes > 0);
    bytes -= (audio.back() == '=') + (audio[audio.size() - 2] == '=');
    assert(bytes == FrameSamples * 2 && pcm[0] == 31);
    assert(queue.append("live", pcm.data(), bytes / 2));
    peak = std::max(peak, queue.queued());
  }
  void tick(uint64_t now) {
    unsigned samples = FrameSamples;
    while (samples) {
      if (!working) {
        if (!queue.take(chunk, queue.initial_samples(), now, 1500, true)) {
          if (first)
            ++underruns;
          break;
        }
        working = true;
        offset = 0;
        if (queue.started(chunk) && !first)
          first = now;
      }
      const auto count = std::min<size_t>(samples, chunk.pcm.size() - offset);
      offset += count;
      drained += count;
      samples -= count;
      if (offset == chunk.pcm.size()) {
        queue.drained(chunk);
        working = false;
      }
    }
  }
  void clear() {
    queue.cancel();
    queue.reset();
    first = 0;
    working = false;
  }
};

struct Device {
  std::string saved;
  std::vector<std::string> sent;
  Sink sink;
  bool ready = false, storage_failure = false;
  int failure = -1;
  std::vector<std::string> delegated;
  unsigned interruptions = 0, interruption_acks = 0, interruption_resumes = 0;
  pikoo::FamilyStore store{[&](const std::string &value) {
    if (storage_failure)
      return false;
    saved = value;
    return true;
  }};
  pikoo::LiveAgent agent{store,
                         {[&](const std::string &s) {
                            sent.push_back(s);
                            return true;
                          },
                          [&](unsigned rate) {
                            assert(sink.queue.set_sample_rate(rate));
                            ready = true;
                          },
                          [&](const std::string &audio) {
                            if (ready)
                              sink.write(audio);
                          },
                          [&](int code) {
                            failure = code;
                            ready = false;
                          },
                          [](const char *) {},
                          [&] {
                            ++interruptions;
                            sink.clear();
                          },
                          [&] { ++interruption_acks; },
                          [&] { ++interruption_resumes; },
                          [&](const std::string &id, const std::string &history,
                              uint64_t) { delegated.push_back(id + history); },
                          [] {}}};
  pikoo::HttpRequest request;
  unsigned backend_results = 0;
  pikoo::BackendAgent backend{
      store, [this](pikoo::HttpRequest r) { request = std::move(r); },
      [this](const std::string &, const std::string &) { ++backend_results; }};
  pikoo::sim::PluginHost plugins{backend};

  void start(uint64_t now) {
    ready = false;
    failure = -1;
    sent.clear();
    pikoo::AgentConfig config;
    config.live.model = "test-live";
    config.llm.model = "test-llm";
    agent.configure(config);
    assert(plugins.configure(config, &agent));
    agent.start(now, false);
  }
  void stop() {
    agent.flush_context();
    agent.reset();
    ready = false;
    sink.clear();
  }
};

std::string decision(const char *id, const char *choice) {
  return std::string(
             R"({"type":"decision.event","source_event_type":"session.input_transcript.delta","source_event_id":")") +
         id +
         R"(","event":{"type":"decision.completed","decision":{"answers":[{"name":"interaction","choice":")" +
         choice + R"("}]}}})";
}
void headless_tools() {
  auto config =
      pikoo::parse(R"({"version":1,"wifi":{"ssid":"test","password":""},
    "llm":{"url":"https://fixture.test/reason","model":"test"}})");
  pikoo::AgentConfig parsed;
  std::string error;
  assert(pikoo::decode_config(pikoo::json(config.get()), parsed, error));
  assert(parsed.live.url.empty());

  pikoo::FamilyStore store([](const std::string &) { return true; });
  pikoo::BackendAgent backend(
      store, [](pikoo::HttpRequest) {},
      [](const std::string &, const std::string &) {});
  pikoo::sim::PluginHost plugins(backend);
  // The installer cannot silently expose tools owned by a different manifest.
  assert(!plugins.runtime.configure(parsed, true, [](pikoo::PluginRuntime &r) {
    return r.install({"wrong", "Invalid adapter", "[]", "[]", "read", "test", 1},
                     {"missing_tool"}, [](pikoo::PluginRuntime &host, const pikoo::PluginManifest &) {
                       return host.backend.register_clock_tool([] { return true; });
                     });
  }));
  assert(backend.tools().size() == 0 && plugins.runtime.capabilities.skills().empty());
  assert(plugins.configure(parsed));
  const auto schemas = pikoo::json(backend.tools().schemas().get());
  assert(schemas.find("memory_save") != std::string::npos);
  assert(schemas.find("device_capabilities") != std::string::npos);
  assert(plugins.runtime.capabilities.skills().find("# Memory") != std::string::npos);
  parsed.plugins.push_back({"volume", false});
  assert(plugins.configure(parsed));
  assert(pikoo::json(backend.tools().schemas().get()).find("body_set_audio") ==
         std::string::npos);
  assert(plugins.runtime.capabilities.skills().find("Speaker volume") == std::string::npos);
}

void run_regressions() {
  headless_tools();
  Device device;
  const auto pcm = frame();
  device.start(100);
  assert(device.sent.size() == 1 &&
         device.sent[0].find("test-live") != std::string::npos);
  device.agent.receive(pcm, 101);
  assert(!device.ready && !device.sink.queue.queued());
  device.agent.receive(Started, 102);
  assert(device.ready);
  device.agent.receive(pcm, 103);
  assert(device.sink.queue.queued() == FrameSamples);
  device.stop();
  device.agent.receive(pcm, 104);
  assert(device.sink.queue.queued() == 0);
  device.start(1000);
  device.agent.receive(Started, 1001);
  device.agent.receive(
      R"({"type":"session.input_transcript.delta","event_id":"tv","delta":"电视对白"})",
      2000);
  device.agent.receive(decision("tv", "ignore"), 3000);
  device.agent.tick(7100);
  assert(device.store.history()->child == nullptr);
  assert(device.agent.sleep_due(61000, false));
  device.agent.receive(
      R"({"type":"session.input_transcript.delta","event_id":"user","delta":"问 Pikoo 的问题"})",
      62000);
  device.agent.receive(
      R"({"type":"session.output_transcript.delta","delta":"先回答"})", 62050);
  device.agent.receive(decision("tv", "farewell"), 62100);
  device.agent.receive(decision("user", "addressed"), 62200);
  device.agent.tick(63000);
  assert(pikoo::json(device.store.history().get()).find("问 Pikoo 的问题") !=
         std::string::npos);
  assert(pikoo::json(device.store.history().get()).find("电视对白") ==
         std::string::npos);
  assert(!device.agent.sleep_due(67000, false));
  device.agent.receive(
      R"({"type":"session.input_transcript.delta","event_id":"bye","delta":"Pikoo 再见"})",
      69000);
  device.agent.receive(decision("bye", "farewell"), 69300);
  device.agent.receive(pcm, 70000);
  assert(!device.agent.sleep_due(71000, false));
  assert(!device.agent.sleep_due(72000, true));
  assert(!device.agent.sleep_due(72000, false));
  device.agent.receive(pcm,
                       74400); // Continuous packets must not postpone sleep.
  assert(device.agent.sleep_due(74401, false));
  assert(!device.agent.sleep_due(74401, true));

  // Delivery stalls must not turn a continuous spoken sentence into many
  // history entries, and outstanding Decisions may overlap later fragments.
  Device transcripts;
  transcripts.start(100);
  transcripts.agent.receive(Started, 101);
  transcripts.agent.receive(
      R"({"type":"session.input_transcript.delta","event_id":"u1","delta":"请记住"})",
      200);
  transcripts.agent.receive(
      R"({"type":"session.input_transcript.delta","event_id":"u2","delta":"蓝色"})",
      300);
  transcripts.agent.receive(decision("u1", "addressed"), 400);
  transcripts.agent.receive(decision("u2", "addressed"), 500);
  transcripts.agent.receive(
      R"({"type":"session.output_transcript.delta","delta":"好的，","start_ms":1000,"end_ms":1300})",
      600);
  transcripts.agent.tick(1600);
  transcripts.agent.receive(
      R"({"type":"session.output_transcript.delta","delta":"已经记住。","start_ms":1300,"end_ms":1900})",
      2700);
  transcripts.agent.tick(3700);
  assert(cJSON_GetArraySize(transcripts.store.history().get())==1);
  transcripts.agent.memory.queued(1, 16000, true, 3800);
  transcripts.agent.memory.played(1, 0, 5100);
  auto history = transcripts.store.history();
  auto turns = history.get();
  auto content_of = [](const cJSON *item) {
    return pikoo::text(cJSON_GetArrayItem(pikoo::field(item,"content"),0),"text");
  };
  assert(cJSON_GetArraySize(turns)==2);
  assert(content_of(cJSON_GetArrayItem(turns,0))=="请记住蓝色");
  assert(content_of(cJSON_GetArrayItem(turns,1))=="好的，已经记住。");
  assert(transcripts.store.snapshot().find("蓝色")==std::string::npos);
  transcripts.agent.receive(
      R"({"type":"session.output_transcript.delta","delta":"下一句。","start_ms":4000,"end_ms":4500})",
      5200);
  transcripts.agent.memory.queued(1, 8000, true, 5300);
  transcripts.agent.memory.played(1, 0, 6700);
  transcripts.agent.flush_context();
  assert(cJSON_GetArraySize(transcripts.store.history().get()) == 3);
  Device long_reply;
  long_reply.start(100);
  long_reply.agent.receive(Started, 101);
  long_reply.agent.memory.addressed("say it");
  std::string long_text;
  for (unsigned i = 0; i < 400; ++i)
    long_text += "猫";
  long_reply.agent.receive(
      "{\"type\":\"session.output_transcript.delta\",\"delta\":\"" + long_text +
          "\",\"start_ms\":0,\"end_ms\":16000}",
      200);
  long_reply.agent.memory.queued(1, 256000, true, 300);
  long_reply.agent.memory.played(1, 0, 17000);
  long_reply.agent.flush_context();
  history = long_reply.store.history();
  std::string recovered;
  for (auto turn = history->child; turn;
       turn = turn->next) {
    auto fragment = content_of(turn);
    assert(fragment.size() <= 512 && fragment.size() % 3 == 0);
    recovered += fragment;
  }
  assert(recovered == long_text);

  Device pressed;
  pressed.start(100);
  pressed.agent.receive(Started, 101);
  pressed.agent.receive(pcm, 102);
  pressed.agent.interrupt(103);
  assert(pressed.interruptions == 1 && pressed.sink.queue.queued() == 0);
  const auto sent = pressed.sent.size();
  pressed.agent.interrupt(104);
  pressed.agent.receive(pcm, 105);
  assert(pressed.sent.size() == sent && pressed.sink.queue.queued() == 0);
  assert(pikoo::text(pikoo::parse(pressed.sent.back()).get(), "type") ==
         "session.instructions.append");

  Device interrupted;
  interrupted.start(100);
  interrupted.agent.receive(Started, 101);
  interrupted.agent.receive(pcm, 102);
  interrupted.agent.receive(
      R"({"type":"session.input_transcript.delta","event_id":"stop","delta":"停一下"})",
      200);
  interrupted.agent.receive(decision("stop", "interrupt"), 300);
  assert(interrupted.interruptions == 1 &&
         interrupted.sink.queue.queued() == 0);
  interrupted.agent.receive(pcm, 301);
  assert(interrupted.sink.queue.queued() == 0);
  interrupted.agent.receive(
      R"({"type":"session.instructions.appended","client_event_id":"unrelated"})",
      302);
  interrupted.agent.receive(pcm, 303);
  assert(interrupted.sink.queue.queued() == 0 &&
         interrupted.interruption_acks == 0);
  auto instruction = pikoo::parse(interrupted.sent.back());
  assert(pikoo::text(instruction.get(), "type") ==
         "session.instructions.append");
  const auto instruction_id = pikoo::text(instruction.get(), "event_id");
  interrupted.agent.receive("{\"type\":\"session.instructions.appended\",\"end_"
                            "ms\":1400,\"client_event_id\":\"" +
                                instruction_id + "\"}",
                            304);
  interrupted.agent.receive(pcm, 305);
  assert(interrupted.sink.queue.queued() == FrameSamples &&
         interrupted.interruption_acks == 1);
  interrupted.agent.receive(
      R"({"type":"session.output_transcript.delta","delta":"旧内容","start_ms":1300,"end_ms":1400})",
      306);
  assert(interrupted.interruption_resumes == 0);
  interrupted.agent.receive(
      R"({"type":"session.output_transcript.delta","delta":"收到。","start_ms":1500,"end_ms":1800})",
      307);
  assert(interrupted.interruption_resumes == 1);
  interrupted.agent.receive(
      R"({"type":"session.input_transcript.delta","event_id":"stop-again","delta":"不要继续"})",
      3000);
  interrupted.agent.receive(decision("stop-again", "interrupt"), 3100);
  interrupted.agent.tick(8100);
  interrupted.agent.receive(pcm, 8101);
  assert(interrupted.failure == 0 && interrupted.sink.queue.queued() == 0);
  Device constrained;
  constrained.start(100);
  constrained.agent.receive(Started, 101);
  constrained.agent.receive(
      R"({"type":"session.input_transcript.delta","event_id":"constraint1","delta":"不要"})",
      200);
  constrained.agent.receive(decision("constraint1", "interrupt"), 201);
  constrained.agent.receive(
      R"({"type":"session.input_transcript.delta","event_id":"constraint2","delta":"修改"})",
      300);
  constrained.agent.receive(decision("constraint2", "addressed"), 301);
  assert(constrained.interruptions == 0 && constrained.sent.size() == 1);
  constrained.agent.receive(
      R"({"type":"session.input_transcript.delta","event_id":"split-stop1","delta":"停"})",
      4000);
  constrained.agent.receive(decision("split-stop1", "interrupt"), 4001);
  assert(constrained.interruptions == 0);
  constrained.agent.receive(
      R"({"type":"session.input_transcript.delta","event_id":"split-stop2","delta":"一下"})",
      4100);
  constrained.agent.receive(decision("split-stop2", "interrupt"), 4101);
  assert(constrained.interruptions == 1);

  const char *add = R"({"group":"shopping","operation":"add","entry":"奶酪"})";
  const char *remove =
      R"({"group":"shopping","operation":"remove","entry":"奶酪"})";
  const char *list = R"({"group":"shopping","operation":"list"})";
  assert(device.store.call("one", "family_list", add) == R"({"ok":true})");
  auto saved = device.saved;
  device.storage_failure = true;
  assert(
      device.store.call("two", "family_list", remove).find("storage_failed") !=
      std::string::npos);
  assert(device.saved == saved &&
         device.store.call("list", "family_list", list).find("奶酪") !=
             std::string::npos);
  Device reboot;
  assert(reboot.store.load(saved));
  assert(!reboot.store.load(saved + "garbage"));
  assert(reboot.store.call("one", "family_list", add).find("already_applied") !=
         std::string::npos);
  assert(reboot.store.call("two", "family_list", remove) == R"({"ok":true})");
  assert(reboot.store.call("list", "family_list", list) == R"({"entries":[]})");
  assert(reboot.store.history()->child == nullptr);

  Device announcements;
  announcements.start(100);
  announcements.agent.announce(false);
  assert(announcements.sent.size() == 1);
  announcements.agent.receive(Started, 101);
  announcements.agent.announce(false);
  assert(announcements.sent.back().find("session.commentary.append") != std::string::npos);
  assert(announcements.sent.back().find("greet") != std::string::npos);
  announcements.agent.announce(true);
  assert(announcements.sent.back().find("goodbye") != std::string::npos);

  Device delegated;
  delegated.start(100);
  delegated.agent.receive(Started, 101);
  delegated.agent.receive(
      R"({"type":"session.input_transcript.delta","event_id":"task","delta":"清单有什么"})",
      200);
  const auto request =
      R"({"type":"session.delegation.created","delegation":{"id":"task-1","target":"client"}})";
  delegated.agent.receive(request, 210);
  assert(delegated.delegated.empty());
  delegated.agent.receive(decision("task", "addressed"), 220);
  assert(delegated.delegated.size() == 1 &&
         delegated.delegated[0].find("清单有什么") != std::string::npos);
  delegated.agent.receive(request, 230);
  assert(delegated.delegated.size() == 1);
  delegated.agent.result("task-1", "已确认的清单内容");
  assert(delegated.sent.back().find("session.commentary.append") !=
         std::string::npos);
  delegated.agent.receive(
      R"({"type":"response.event","delegation_id":"d","event":{"type":"response.completed"}})",
      240);
  assert(delegated.sent.size() == 2);
  reboot.stop();
  reboot.sent.clear();
  reboot.agent.start(100, false, 24000);
  assert(reboot.sent.size() == 1 &&
         reboot.sent[0].find("24000") != std::string::npos);
  reboot.agent.receive(Started, 110);
  assert(reboot.failure == 4003);
  reboot.stop();
  reboot.agent.start(120, false, 24000);
  reboot.agent.receive(
      R"({"type":"session.started","session":{"audio":{"format":{"type":"audio/pcm","rate":24000}}}})",
      130);
  assert(reboot.ready && reboot.sink.queue.sample_rate() == 24000);
  pikoo::LiveUpload24k converter;
  int16_t samples[] = {0, 300, 600, 900}, up[6]{};
  assert(converter.convert(samples, 2, up) == 3);
  assert(converter.convert(samples + 2, 2, up + 3) == 3);
  assert((std::vector<int16_t>(up, up + 6) ==
          std::vector<int16_t>{0, 0, 200, 400, 600, 800}));
  assert(pikoo::connect_request("service.example", 8443, "ZmFrZTp0ZXN0")
             .find("CONNECT service.example:8443 ") == 0);
  assert(
      pikoo::connect_request("service.example", 443, "x\r\nheader: y").empty());
  assert(pikoo::connect_status("HTTP/1.1 200 Connection established\r\n\r\n") ==
         200);
  assert(pikoo::connect_status(
             "HTTP/1.1 407 Proxy Authentication Required\r\n\r\n") == 407);
  assert(pikoo::connect_status("HTTP/1.1 2000 Invalid\r\n\r\n") == -1);
}

int percentile(std::vector<int> data, unsigned p) {
  std::sort(data.begin(), data.end());
  return data[(data.size() * p + 99) / 100 - 1];
}
void bench(unsigned seconds, bool realtime) {
  Device device;
  const auto pcm = frame();
  std::vector<int> first_pcm, first_play, core_us;
  const auto start = Clock::now();
  const auto cpu = std::clock();
  uint64_t clock = 1;
  std::vector<uint16_t> eyes(2 * pikoo::eyes::EyePixels);
  pikoo::eyes::Animator animator;
  uint64_t eye_checksum = 0;
  for (int i = 0; i < 100; ++i) {
    device.stop();
    device.start(clock);
    device.agent.receive(Started, clock + 5);
    first_pcm.push_back(30);
    for (uint64_t t = clock + 30; t < clock + 2030; t += FrameMs) {
      auto at = Clock::now();
      device.agent.receive(pcm, t);
      core_us.push_back(
          int(std::chrono::duration_cast<std::chrono::microseconds>(
                  Clock::now() - at)
                  .count()));
      device.sink.tick(t);
    }
    assert(device.ready && device.sink.first && device.sink.underruns == 0);
    first_play.push_back(int(device.sink.first - clock));
    clock += 3000;
  }
  device.stop();
  device.start(clock);
  device.agent.receive(Started, clock + 1);
  auto &backend = device.backend;
  auto &request = device.request;
  auto &backend_results = device.backend_results;
  unsigned backend_jobs = 0;
  pikoo::AgentConfig config;
  config.name = "Pikoo";
  config.language = "zh-CN";
  config.llm = {"openai_responses", "https://fixture.test/reason", "fake-key",
                "fixture-model"};
  assert(device.plugins.configure(config, &device.agent));
  long rss_warm = 0;
  for (uint64_t i = 0, frames = uint64_t(seconds) * 1000 / FrameMs; i < frames;
       ++i) {
    const auto time = clock + FrameMs * (i + 1);
    if (realtime)
      std::this_thread::sleep_until(
          start + std::chrono::milliseconds(FrameMs * (i + 1)));
    auto at = Clock::now();
    device.agent.receive(pcm, time);
    if (core_us.size() < 20000)
      core_us.push_back(
          int(std::chrono::duration_cast<std::chrono::microseconds>(
                  Clock::now() - at)
                  .count()));
    device.sink.tick(time);
    device.agent.tick(time);
    if (i % 25 == 0) {
      backend.start("soak-" + std::to_string(i),
                    R"([{"role":"user","content":[{"type":"input_text","text":"Add fixture item to my shopping list"}]}])", time);
      const auto call =
          std::string(
              R"({"status":"completed","output":[{"type":"function_call","call_id":"soak-)") +
          std::to_string(i) +
          R"(","name":"family_list","arguments":"{\"group\":\"shopping\",\"operation\":\"add\",\"entry\":\"fixture item\"}"}]})";
      backend.complete({request.token, 200, call}, time + 1);
      backend.complete(
          {request.token, 200,
           R"({"status":"completed","output":[{"type":"message","role":"assistant","content":[{"type":"output_text","text":"Saved"}]}]})"},
          time + 2);
      ++backend_jobs;
      if (i >= 1500 && !rss_warm) {
        rusage warm{};
        getrusage(RUSAGE_SELF, &warm);
        rss_warm = warm.ru_maxrss;
      }
    }
    if (i % 25 == 0) {
      const auto pose =
          animator.update({pikoo::eyes::State::Speaking, double(time), 17});
      for (int side = 0; side < 2; ++side)
        assert(pikoo::eyes::render_fast(
            pose, side, eyes.data() + side * pikoo::eyes::EyePixels,
            pikoo::eyes::EyePixels));
      // Sample across both eyes, even on a one-second smoke run.
      for (size_t pixel = 0; pixel < eyes.size(); pixel += 997)
        eye_checksum += eyes[pixel];
      if (realtime && i % 1500 == 0) {
        rusage current{};
        getrusage(RUSAGE_SELF, &current);
        std::cerr << "{\"elapsed_seconds\":" << i / 25
                  << ",\"underruns\":" << device.sink.underruns
                  << ",\"maxrss_native_units\":" << current.ru_maxrss << "}\n";
      }
    }
  }
  assert(device.sink.underruns == 0 && eye_checksum > 0 &&
         backend_jobs == backend_results);
  assert(device.store.snapshot().size() <= pikoo::FamilyStore::Capacity);
  rusage usage{};
  getrusage(RUSAGE_SELF, &usage);
  std::cout << "{\"reconnections\":100,\"stream_seconds\":" << seconds
            << ",\"real_time\":" << (realtime ? "true" : "false")
            << ",\"scripted_first_pcm_ms_p50\":" << percentile(first_pcm, 50)
            << ",\"scripted_first_pcm_ms_p95\":" << percentile(first_pcm, 95)
            << ",\"virtual_play_ms_p50\":" << percentile(first_play, 50)
            << ",\"virtual_play_ms_p95\":" << percentile(first_play, 95)
            << ",\"edge_processing_us_p95\":" << percentile(core_us, 95)
            << ",\"peak_samples\":" << device.sink.peak
            << ",\"underruns\":" << device.sink.underruns
            << ",\"backend_jobs\":" << backend_jobs
            << ",\"backend_results\":" << backend_results
            << ",\"maxrss_warm_native_units\":" << rss_warm
            << ",\"cpu_seconds\":"
            << double(std::clock() - cpu) / CLOCKS_PER_SEC
            << ",\"maxrss_native_units\":" << usage.ru_maxrss
            << ",\"eye_checksum\":" << eye_checksum << "}\n";
}
} // namespace

namespace {
void wire() {
  Device device;
  uint64_t now = 1;
  std::string line;
  while (std::getline(std::cin, line)) {
    auto request = pikoo::parse(line);
    const auto action = pikoo::text(request.get(), "op");
    device.sent.clear();
    if (action == "connect") {
      device.stop();
      device.start(now);
    } else if (action == "close") {
      device.stop();
    } else if (action == "receive") {
      device.agent.receive(pikoo::text(request.get(), "message"), now);
    } else if (action == "drain") {
      device.sink.tick(now);
    }
    now += FrameMs;
    auto reply = pikoo::object();
    cJSON_AddBoolToObject(reply.get(), "ready", device.ready);
    cJSON_AddNumberToObject(reply.get(), "queued", device.sink.queue.queued());
    cJSON_AddNumberToObject(reply.get(), "drained", device.sink.drained);
    auto messages = cJSON_AddArrayToObject(reply.get(), "send");
    for (const auto &message : device.sent)
      cJSON_AddItemToArray(messages, cJSON_CreateString(message.c_str()));
    std::cout << pikoo::json(reply.get()) << std::endl;
  }
}
} // namespace

int main(int argc, char **argv) {
  if (argc == 2 && std::string(argv[1]) == "--wire") {
    wire();
    return 0;
  }
  run_regressions();
  const unsigned seconds = argc > 1 ? std::stoul(argv[1]) : 15;
  if (seconds == 0)
    return 0;
  bench(seconds, argc > 2 && std::string(argv[2]) == "--realtime");
}
