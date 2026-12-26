#include "pikoo_body.hpp"
#include "pikoo_plugin.hpp"
#include "pikoo_vision.hpp"
#include <cassert>
#include <iostream>
using namespace pikoo;
int main() {
  int db = -24, brightness = 100, calls = 0;
  bool save = true, fail = false;
  std::string action;
  Body b(
      [&](int v) {
        ++calls;
        if (!fail)
          db = v;
        return Body::Applied{!fail, save && !fail, db};
      },
      [&](int v) {
        brightness = v;
        return Body::Applied{true, save, v};
      },
      [&](const std::string &v) {
        action = v;
        return true;
      });
  b.initialize(db, brightness);
  auto call = [&](std::string id, std::string tool, std::string args,
                  int at = 100) { return parse(b.call(id, tool, args, at)); };
  auto r = call("1", "body_set_audio", R"({"mode":"delta_db","value":3})");
  assert(db == -21 && calls == 1 && cJSON_IsTrue(field(r.get(), "saved")));
  call("1", "body_set_audio", R"({"mode":"delta_db","value":3})");
  assert(db == -21 && calls == 1);
  assert(text(call("1", "body_set_audio", R"({"mode":"delta_db","value":-3})").get(),
              "error") == "call_id_conflict");
  call("2", "body_set_audio", R"({"mode":"percent","value":50})");
  assert(db == -25);
  call("3", "body_set_audio", R"({"mode":"delta_db","value":50})");
  assert(db == 0);
  call("4", "body_set_audio", R"({"mode":"delta_db","value":3})");
  assert(db == 0);
  assert(!text(call("5", "body_set_audio", R"({"mode":"gain_db","value":-51})").get(), "error")
              .empty());
  assert(
      !text(call("6", "body_set_audio", R"({"mode":"percent","value":20.5})").get(), "error")
           .empty());
  call("7", "body_set_display", R"({"mode":"delta_percent","value":-10})");
  assert(brightness == 90);
  call("8", "body_set_display", R"({"mode":"percent","value":0})");
  assert(brightness == 0);
  save = false;
  r = call("9", "body_set_audio", R"({"mode":"gain_db","value":-10})");
  assert(cJSON_IsTrue(field(r.get(), "applied")) &&
         !cJSON_IsTrue(field(r.get(), "saved")));
  fail = true;
  r = call("10", "body_set_audio", R"({"mode":"gain_db","value":-20})");
  assert(!cJSON_IsTrue(field(r.get(), "applied")) && db == -10);
  call("11", "body_perform", R"({"action":"happy"})");
  eyes::Input i;
  i.state = eyes::State::Listening;
  b.input(i, 101);
  assert(i.state == eyes::State::Happy);
  i.state = eyes::State::Listening;
  b.input(i, 3101);
  assert(i.state == eyes::State::Listening);
  call("12", "body_perform", R"({"action":"curious"})");
  i.state = eyes::State::Muted;
  b.input(i, 101);
  assert(i.state == eyes::State::Muted);
  call("13", "body_perform", R"({"action":"look_left"})");
  i.state = eyes::State::Listening;
  b.input(i, 101);
  assert(i.gaze_x == -1);
  call("14", "body_perform", R"({"action":"look_right"})");
  i.gaze_x = 0;
  b.input(i, 101);
  assert(i.gaze_x == 1);
  call("15", "body_perform", R"({"action":"blink_left"})");
  eyes::Pose p;
  p.state = eyes::State::Listening;
  p.blink = 1;
  b.pose(p, 275);
  assert(p.blink == 0);
  assert(p.command_blink > .99 && p.blink_side == 0);
  b.cancel();
  p.command_blink = 0;
  b.pose(p, 275);
  assert(p.command_blink == 0);
  assert(!text(call("16", "body_perform",
                    R"({"action":"happy","duration_ms":10001})")
                   .get(),
               "error")
              .empty());
  call("17", "body_perform", R"({"action":"mute_microphone"})");
  assert(action == "mute_microphone");
  assert(cJSON_IsFalse(
      field(call("", "body_get_state", "{}").get(), "microphone_enabled")));
  FamilyStore store([](const std::string &) { return true; });
  std::string request;
  BackendAgent agent(
      store, [&](HttpRequest r) { request = r.body; },
      [](const std::string &, const std::string &) {});
  AgentConfig config;
  config.llm = {"openai_responses", "https://llm.fixture.test/v1/responses",
                "", "fixture-llm"};
  {
    const auto visual = visual_question("帮我读一下这页");
    assert(!visual.empty() && visual_question("What time is it?").empty());
    auto photo = vision_request(config, 7, 25000, visual);
    assert(photo.token == 7 && !photo.retry_transport);
    const uint8_t jpeg[] = {255, 216, 255, 217};
    JpegBody payload{jpeg, sizeof(jpeg)};
    auto prefix = photo.body.size();
    assert(payload.write([&](std::string_view s) { photo.body += s; return true; }));
    assert(photo.body.size() == prefix + payload.extra_bytes());
    auto wire = parse(photo.body);
    assert(wire && cJSON_IsFalse(field(wire.get(), "store")));
    auto user = cJSON_GetArrayItem(field(wire.get(), "input"), 0);
    auto parts = field(user, "content");
    assert(cJSON_GetArraySize(parts) == 2);
    auto image = cJSON_GetArrayItem(parts, 1);
    assert(std::string_view(cJSON_GetStringValue(field(image, "type"))) == "input_image");
    assert(std::string_view(cJSON_GetStringValue(field(image, "image_url"))) ==
           "data:image/jpeg;base64,/9j/2Q==");
    const HttpResult ok{7, 200, R"({"status":"completed","output":[
      {"type":"reasoning"},
      {"type":"message","content":[{"type":"output_text","text":"这是一只猫。"}]}]})"};
    assert(vision_answer(ok) == "这是一只猫。");
    assert(vision_answer({7, 401, ok.body}).empty());
    assert(vision_answer({7, 200, R"({"status":"incomplete","output":[]})"}).empty());
    config.llm.protocol = "openai_chat_completions";
    assert(!vision_request(config, 8, 25000, visual).token);
    config.llm.protocol = "openai_responses";

    FamilyStore temporary([](const std::string &) { return true; });
    std::string sent;
    LiveAgent live(temporary, {[&](const std::string &message) {
      sent = message;
      return true;
    }, [](unsigned) {}, [](const std::string &) {}, [](int) {}});
    live.configure(config);
    live.start(1, false, LiveAgent::Rate, true);
    assert(sent.find("session.start") != std::string::npos);
    assert(sent.find("这是一只猫。") == std::string::npos);
    VisionResult seen{1, 2, 3, visual, "这是一只猫。", 200, 25};
    assert(!live.submit_observation(seen));
    live.receive(R"({"type":"session.started"})", 2);
    assert(live.submit_observation(seen) && !live.submit_observation(seen));
    auto update = parse(sent);
    assert(text(update.get(), "type") == "session.commentary.append");
    assert(cJSON_IsNull(field(update.get(), "delegation_id")));
    assert(sent.find("这是一只猫。") != std::string::npos);
    assert(sent.find("input_image") == std::string::npos);
    const auto tag = text(update.get(), "event_id");
    live.receive(R"({"type":"session.commentary.appended","client_event_id":"old"})", 2);
    assert(!live.observation_accepted());
    live.receive(R"({"type":"session.thinking.appended","client_event_id":")" + tag + "\"}", 2);
    assert(!live.observation_accepted());
    live.receive(R"({"type":"session.commentary.appended","client_event_id":")" + tag + "\"}", 3);
    assert(live.observation_accepted());
    assert(live.task_history().find("这是一只猫。") == std::string::npos);
    live.receive(R"({"type":"session.output_transcript.delta","delta":"这是一只猫。" })", 3);
    seen.request_id++;
    assert(live.submit_observation(seen, false));
    assert(sent.find("session.thinking.append") != std::string::npos);
    assert(!live.observation_accepted());
    assert(field(wire.get(), "max_output_tokens")->valueint == 1024);
    assert(sent.find("session.thinking.append") != std::string::npos);
    live.clear_observation();
    // A real Responses envelope, but no transport or camera is used.
    auto reply = parse(ok.body);
    auto message = cJSON_GetArrayItem(field(reply.get(), "output"), 1);
    auto item = cJSON_GetArrayItem(field(message, "content"), 0);
    auto data = parse(
        R"({"title":"一朵花","spoken":"这是一朵向日葵。","objects":["向日葵"],
                        "tags":["植物"],"attributes":["黄色"],"uncertainty":"不知道具体品种"})");
    std::string detail;
    for (int i = 0; i < 90; ++i)
      detail += "黄色的花瓣和绿色的叶子。";
    cJSON_AddStringToObject(data.get(), "description", detail.c_str());
    cJSON_ReplaceItemInObject(item, "text",
                              cJSON_CreateString(json(data.get()).c_str()));
    assert(!decode_vision(ok, seen));
    assert(decode_vision({7, 200, json(reply.get())}, seen));
    assert(seen.details.description == detail.substr(0, 2046));
    ++seen.request_id;
    assert(live.submit_observation(seen, true));
    auto ack = [&](std::string kind) {
      auto request = parse(sent);
      assert(text(request.get(), "content").size() <= 500);
      auto id = text(request.get(), "event_id");
      live.receive(R"({"type":"session.)" + kind +
                       R"(.appended","client_event_id":")" + id + "\"}",
                   4);
      return id;
    };
    assert(sent.find("这是一朵向日葵。") != sent.npos &&
           sent.find("叶子") == sent.npos);
    ack("commentary");
    std::string received;
    int pieces = 0;
    while (true) {
      auto msg = parse(sent);
      assert(text(msg.get(), "type") == "session.thinking.append");
      auto s = text(msg.get(), "content");
      received += text(parse(s.substr(s.find('{'))).get(), "observation");
      auto prior = sent;
      ack("thinking");
      assert(++pieces < 20);
      if (prior == sent)
        break;
    }
    assert(pieces >= 6 && received == "\n" + seen.details.observation());
    assert(live.observation_accepted());
    // ACKs for a retired detail must never deliver bytes to the new picture.
    ++seen.request_id;
    assert(live.submit_observation(seen, false));
    ack("thinking");
    auto stale = text(parse(sent).get(), "event_id");
    ++seen.request_id;
    seen.observation = "A blue ball.";
    seen.details = {};
    assert(live.submit_observation(seen, false));
    const auto latest = sent;
    live.receive(R"({"type":"session.thinking.appended","client_event_id":")" +
                     stale + "\"}",
                 6);
    assert(!live.observation_accepted() && sent == latest);
    live.clear_observation();
    live.flush_context();
    assert(temporary.snapshot().find("这是一只猫。") == std::string::npos);
  }
  constexpr auto request_actions =
      R"([{"role":"user","content":[{"type":"input_text","text":"Turn the volume up and smile"}]}])";
  agent.configure(config);
  for (auto &d : Body::definitions())
    assert(agent.tools().add(d, [](auto &, auto &, auto) {}));
  agent.start("a", request_actions, 0);
  assert(request.find("body_set_audio") != std::string::npos);
  config.llm.protocol = "openai_chat_completions";
  agent.configure(config);
  for (auto &d : Body::definitions())
    agent.tools().add(d, [](auto &, auto &, auto) {});
  agent.start("b", request_actions, 0);
  assert(request.find("body_set_audio") != std::string::npos);
  {
    std::atomic<bool> enabled{true};
    const Plugin plugin{"volume", true, enabled,
                        [] { return PluginState::Ready; }};
    const Plugin absent{"absent", false, enabled,
                        [] { return PluginState::Ready; }};
    int executions = 0;
    int plugin_gain = -24;
    Body volume_body(
        [&](int gain) {
          plugin_gain = gain;
          return Body::Applied{true, true, gain};
        },
        [](int) { return Body::Applied{}; },
        [](const std::string &) { return false; });
    volume_body.initialize(plugin_gain, 100);
    std::string request;
    uint64_t token = 0;
    BackendAgent plugin_agent(
        store,
        [&](HttpRequest r) {
          request = r.body;
          token = r.token;
        },
        [](const std::string &, const std::string &) {});
    config.llm.protocol = "openai_responses";
    plugin_agent.configure(config);
    const PluginTool tool{Body::volume_definition(),
                          [&](const PluginCall &call) {
                            ++executions;
                            return volume_body.call(call.id, "body_set_audio",
                                                    call.arguments, call.now);
                          },
                          []() -> uint64_t { return 102; },
                          "Volume skill fixture"};
    assert(!register_plugin_tool(plugin_agent, absent, tool));
    assert(register_plugin_tool(plugin_agent, plugin, tool));
    assert(!register_plugin_tool(plugin_agent, plugin, tool));
    plugin_agent.start("plugin-on", request_actions, 100);
    assert(request.find("Volume skill fixture") != std::string::npos);
    constexpr auto response =
        R"({"status":"completed","output":[{"type":"function_call","call_id":"sdk-volume","name":"body_set_audio","arguments":"{\"mode\":\"delta_db\",\"value\":3}"}]})";
    enabled = false;
    plugin_agent.complete({token, 200, response}, 101);
    assert(executions == 0 &&
           request.find("unknown_tool") != std::string::npos);
    assert(request.find("Volume skill fixture") == std::string::npos);
    enabled = true;
    plugin_agent.start("plugin-on-again", request_actions, 100);
    plugin_agent.complete({token, 200, response}, 101);
    assert(executions == 1 && plugin_gain == -21 &&
           request.find("previous_gain_db") != std::string::npos);
    plugin_agent.configure(config);
    assert(register_plugin_tool(plugin_agent, plugin, tool));
    plugin_agent.start("plugin-invalid", request_actions, 100);
    plugin_agent.complete(
        {token, 200,
         R"({"status":"completed","output":[{"type":"function_call","call_id":"sdk-invalid","name":"body_set_audio","arguments":"[]"}]})"},
        101);
    assert(executions == 1 &&
           request.find("permission_denied") != std::string::npos);
  }
  fail = false;
  save = true;
  assert(text(call("old", "body_set_audio", R"({"gain_db":-3})").get(),
              "error") == "invalid_setting");
  assert(text(call("old-screen", "body_set_display", R"({"percent":50})").get(),
              "error") == "invalid_setting");
  call("mode-a", "body_set_audio", R"({"mode":"delta_db","value":3})");
  assert(db == -7);
  call("mode-b", "body_set_audio", R"({"mode":"gain_db","value":-20})");
  assert(db == -20);
  call("mode-c", "body_set_audio", R"({"mode":"percent","value":50})");
  assert(db == -25);
  call("mode-d", "body_set_display", R"({"mode":"delta_percent","value":10})");
  assert(brightness == 10);
  assert(!text(call("conflict", "body_set_audio",
                    R"({"delta_db":3,"gain_db":0,"percent":0})")
                   .get(),
               "error")
              .empty());
  assert(!text(call("mode-invalid", "body_set_audio",
                    R"({"mode":"gain_db","value":100})")
                   .get(),
               "error")
              .empty());
  call("default-duration", "body_perform",
       R"({"action":"happy","duration_ms":null})");
  // Report each applied step immediately, while allowing a compound request
  // to continue through subsequent model/tool rounds.
  for (const auto protocol : {"openai_responses", "openai_chat_completions"}) {
    std::vector<HttpRequest> requests;
    std::vector<std::string> replies, progress;
    BackendAgent direct(
        store, [&](HttpRequest q) { requests.push_back(q); },
        [&](const std::string &, const std::string &v) {
          replies.push_back(v);
        },
        [&](const std::string &, const std::string &v) {
          progress.push_back(v);
        });
    config.llm.protocol = protocol;
    direct.configure(config);
    for (auto &d : Body::definitions()) {
      auto definition = parse(d);
      auto name = text(definition.get(), "name");
      assert(direct.tools().add(d, [&, name](const std::string &id,
                                             const std::string &args,
                                             uint64_t at) {
        auto token = direct.token();
        assert(direct.complete_tool(token, id, b.call(id, name, args, at), at));
      }));
    }
    auto tool_response = [&](const char *name, const char *args,
                             const std::string &id) {
      auto r = object();
      auto call = cJSON_CreateObject();
      if (config.llm.protocol == "openai_responses") {
        cJSON_AddStringToObject(r.get(), "status", "completed");
        auto output = cJSON_AddArrayToObject(r.get(), "output");
        cJSON_AddStringToObject(call, "type", "function_call");
        cJSON_AddStringToObject(call, "call_id", id.c_str());
        cJSON_AddStringToObject(call, "name", name);
        cJSON_AddStringToObject(call, "arguments", args);
        cJSON_AddItemToArray(output, call);
      } else {
        auto choices = cJSON_AddArrayToObject(r.get(), "choices");
        auto choice = cJSON_CreateObject();
        cJSON_AddStringToObject(choice, "finish_reason", "tool_calls");
        auto message = cJSON_AddObjectToObject(choice, "message");
        cJSON_AddStringToObject(message, "role", "assistant");
        auto calls = cJSON_AddArrayToObject(message, "tool_calls");
        cJSON_AddStringToObject(call, "id", id.c_str());
        cJSON_AddStringToObject(call, "type", "function");
        auto f = cJSON_AddObjectToObject(call, "function");
        cJSON_AddStringToObject(f, "name", name);
        cJSON_AddStringToObject(f, "arguments", args);
        cJSON_AddItemToArray(calls, call);
        cJSON_AddItemToArray(choices, choice);
      }
      return json(r.get());
    };
    direct.start("body-roundtrip", request_actions, 0);
    auto previous = db;
    auto id = std::string(protocol);
    direct.complete(
        {requests.back().token, 200,
         tool_response("body_set_audio", R"({"mode":"delta_db","value":3})",
                       id + "-volume")},
        100);
    assert(db == previous + 3 && requests.size() == 2 && replies.empty() &&
           progress.size() == 1);
    direct.complete(
        {requests.back().token, 200,
         tool_response("body_perform", R"({"action":"happy"})", id + "-smile")},
        200);
    assert(requests.size() == 3 && replies.empty() && progress.size() == 2);
    auto final =
        config.llm.protocol == "openai_responses"
            ? R"({"status":"completed","output":[{"type":"message","content":[{"type":"output_text","text":"done"}]}]})"
            : R"({"choices":[{"finish_reason":"stop","message":{"role":"assistant","content":"done"}}]})";
    direct.complete({requests.back().token, 200, final}, 300);
    assert(!direct.busy() && replies.size() == 1 &&
           replies.back().find("body_set_audio") != std::string::npos &&
           replies.back().find("body_perform") != std::string::npos);
    direct.start("body-followup-failure", request_actions, 400);
    direct.complete({requests.back().token, 200,
                     tool_response("body_perform", R"({"action":"curious"})",
                                   id + "-partial")},
                    500);
    direct.complete({requests.back().token, 503, "{}"}, 600);
    assert(!direct.busy() &&
           replies.back().find("Authoritative body receipts") !=
               std::string::npos &&
           replies.back().find("applied") != std::string::npos);
  }
  // A step accepted before the deadline may commit just after it. Keep its
  // proof and progress, but never start another step after expiration.
  {
    std::vector<HttpRequest> requests;
    std::vector<std::string> replies, progress;
    BackendAgent deadline(
        store, [&](HttpRequest r) { requests.push_back(r); },
        [&](const std::string &, const std::string &r) {
          replies.push_back(r);
        },
        [&](const std::string &, const std::string &r) {
          progress.push_back(r);
        });
    config.llm.protocol = "openai_responses";
    deadline.configure(config);
    for (const auto &definition : Body::definitions()) {
      auto schema = parse(definition);
      auto name = text(schema.get(), "name");
      deadline.tools().add(definition, [&, name](const std::string &id,
                                                 const std::string &args,
                                                 uint64_t at) {
        auto token = deadline.token();
        auto result = b.call(id, name, args, at);
        assert(deadline.complete_tool(token, id, result, 30001));
      });
    }
    deadline.start("expiry", request_actions, 0);
    auto before = calls;
    deadline.complete(
        {requests.back().token, 200,
         R"({"status":"completed","output":[{"type":"function_call","name":"body_set_audio","call_id":"expiry-audio","arguments":"{\"mode\":\"delta_db\",\"value\":3}"},{"type":"function_call","name":"body_perform","call_id":"must-not-run","arguments":"{\"action\":\"happy\"}"}]})"},
        29999);
    assert(calls == before + 1 && progress.size() == 1 && replies.size() == 1 &&
           !deadline.busy());
    assert(replies.back().find("expiry") != std::string::npos ||
           replies.back().find("deadline") != std::string::npos);
    assert(replies.back().find("body_set_audio") != std::string::npos &&
           replies.back().find("body_perform") == std::string::npos);
  }
  // Live can speak a promise without creating a client delegation. Route an
  // addressed body candidate once, while preserving the semantic tool boundary.
  FamilyStore routed_store([](const std::string &) { return true; });
  std::vector<std::string> wire;
  unsigned delegations = 0;
  std::string delegated_id;
  LiveAgent::Output out;
  out.send = [&](const std::string &v) {
    wire.push_back(v);
    return true;
  };
  out.ready = [](unsigned) {};
  out.audio = [](const std::string &) {};
  out.failed = [](int) { assert(false); };
  out.delegate = [&](const std::string &id, const std::string &history,
                     uint64_t) {
    ++delegations;
    delegated_id = id;
    assert(history.find("volume") != std::string::npos);
  };
  LiveAgent live(routed_store, out);
  live.configure(config);
  live.start(100, false);
  live.receive(R"({"type":"session.started"})", 101);
  auto utterance =
      R"({"type":"session.input_transcript.delta","event_id":"body-request","delta":"turn your volume up"})";
  auto addressed =
      R"({"type":"decision.event","source_event_id":"body-request","source_event_type":"session.input_transcript.delta","event":{"type":"decision.completed","decision":{"answers":[{"name":"interaction","choice":"addressed"}]}}})";
  live.receive(utterance, 200);
  live.receive(addressed, 300);
  live.tick(2801);
  assert(delegations == 1);
  live.tick(2802);
  assert(delegations == 1);
  live.receive(
      R"({"type":"session.input_transcript.delta","event_id":"body-tail","delta":" a little"})",
      2850);
  live.receive(
      R"({"type":"decision.event","source_event_id":"body-tail","source_event_type":"session.input_transcript.delta","event":{"type":"decision.completed","decision":{"answers":[{"name":"interaction","choice":"addressed"}]}}})",
      2900);
  live.receive(
      R"({"type":"session.delegation.created","delegation":{"id":"late-provider","target":"client"}})",
      3000);
  assert(delegations == 1);
  live.body_progress(R"({"applied":true,"saved":true,"gain_db":-9})");
  assert(wire.back().find("Verified completed body step") != std::string::npos);
  live.result(delegated_id, "applied and saved");
  assert(wire.back().find("late-provider") != std::string::npos);
  live.reset();
  live.start(2000, false);
  live.receive(R"({"type":"session.started"})", 2001);
  live.receive(utterance, 2100);
  live.receive(
      R"({"type":"decision.event","source_event_id":"body-request","source_event_type":"session.input_transcript.delta","event":{"type":"decision.completed","decision":{"answers":[{"name":"interaction","choice":"ignore"}]}}})",
      2200);
  live.tick(3300);
  assert(delegations == 1);
  // Provider delegation must wait for the body utterance's trailing value.
  LiveAgent::Output split_out = out;
  unsigned split_calls = 0;
  split_out.delegate = [&](const std::string &, const std::string &history,
                           uint64_t) {
    ++split_calls;
    assert(history.find("eyes") != std::string::npos);
    assert(history.find("little") != std::string::npos);
  };
  LiveAgent split(routed_store, split_out);
  split.configure(config);
  split.start(100, false);
  split.receive(R"({"type":"session.started"})", 101);
  split.receive(
      R"({"type":"session.input_transcript.delta","event_id":"head","delta":"dim your eyes"})",
      200);
  split.receive(
      R"({"type":"decision.event","source_event_id":"head","source_event_type":"session.input_transcript.delta","event":{"type":"decision.completed","decision":{"answers":[{"name":"interaction","choice":"addressed"}]}}})",
      300);
  split.receive(
      R"({"type":"session.delegation.created","delegation":{"id":"early-provider","target":"client"}})",
      350);
  assert(split_calls == 0);
  split.receive(
      R"({"type":"session.input_transcript.delta","event_id":"tail","delta":" a little"})",
      2200);
  split.receive(
      R"({"type":"decision.event","source_event_id":"tail","source_event_type":"session.input_transcript.delta","event":{"type":"decision.completed","decision":{"answers":[{"name":"interaction","choice":"addressed"}]}}})",
      2300);
  split.tick(4700);
  assert(split_calls == 0);
  split.tick(4801);
  assert(split_calls == 1);
  // A single decision for the tail can represent a coalesced whole utterance.
  unsigned coalesced_calls = 0;
  split_out.delegate = [&](const std::string &, const std::string &history,
                           uint64_t) {
    ++coalesced_calls;
    assert(history.find("set volume to fifty percent") != std::string::npos);
  };
  LiveAgent coalesced(routed_store, split_out);
  coalesced.configure(config);
  coalesced.start(100, false);
  coalesced.receive(R"({"type":"session.started"})", 101);
  coalesced.receive(
      R"({"type":"session.input_transcript.delta","event_id":"head","delta":"set volume to "})",
      200);
  coalesced.receive(
      R"({"type":"session.input_transcript.delta","event_id":"tail","delta":"fifty percent"})",
      300);
  coalesced.receive(
      R"({"type":"decision.event","source_event_id":"tail","source_event_type":"session.input_transcript.delta","event":{"type":"decision.completed","decision":{"answers":[{"name":"interaction","choice":"addressed"}]}}})",
      400);
  coalesced.tick(2901);
  assert(coalesced_calls == 1);
  coalesced.receive(
      R"({"type":"decision.event","source_event_id":"head","source_event_type":"session.input_transcript.delta","event":{"type":"decision.completed","decision":{"answers":[{"name":"interaction","choice":"ignore"}]}}})",
      3000);
  coalesced.tick(6000);
  assert(coalesced_calls == 1);
  // Live can emit the leading word after the middle, both before and after
  // the first interaction decision. It must not become a different request.
  for (bool split_decision : {false,true}) {
    FamilyStore ram([](const std::string &) { return true; });
    LiveAgent test(ram, out);
    test.configure(config);
    test.start(100, false);
    test.receive(R"({"type":"session.started"})", 101);
    test.receive(R"({"type":"session.input_transcript.delta","event_id":"middle","delta":"加四","start_ms":200,"end_ms":400})", 200);
    if (split_decision)
      test.receive(R"({"type":"decision.event","source_event_type":"session.input_transcript.delta","source_event_id":"middle","event":{"type":"decision.completed","decision":{"answers":[{"name":"interaction","choice":"addressed"}]}}})", 210);
    test.receive(R"({"type":"session.input_transcript.delta","event_id":"first","delta":"五","start_ms":0,"end_ms":200})", 220);
    test.receive(R"({"type":"session.input_transcript.delta","event_id":"end","delta":"等于几","start_ms":400,"end_ms":600})", 230);
    test.receive(R"({"type":"session.input_transcript.delta","event_id":"extra","delta":"later","start_ms":0,"end_ms":200})", 240);
    test.receive(R"({"type":"decision.event","source_event_type":"session.input_transcript.delta","source_event_id":"end","event":{"type":"decision.completed","decision":{"answers":[{"name":"interaction","choice":"addressed"}]}}})", 250);
    const auto history = test.task_history();
    assert(history.find("五加四等于几") != std::string::npos);
    assert(history.find("later") == std::string::npos);
    assert(json(ram.history().get()).find("五加四等于几") != std::string::npos);
  }
  {
    FamilyStore ram([](const std::string &) { return true; });
    auto local = out;
    local.delegate = [](const std::string &,const std::string &history,uint64_t) {
      assert(history.find("do not turn your volume up") != std::string::npos);
    };
    LiveAgent test(ram, local);
    test.configure(config);
    test.start(100,false);
    test.receive(R"({"type":"session.started"})",101);
    test.receive(R"({"type":"session.input_transcript.delta","event_id":"action","delta":"turn your volume up","start_ms":700,"end_ms":900})",200);
    test.receive(R"({"type":"session.input_transcript.delta","event_id":"neg","delta":"do ","start_ms":500,"end_ms":700})",220);
    test.receive(R"({"type":"session.input_transcript.delta","event_id":"neg2","delta":"not ","start_ms":500,"end_ms":700})",240);
    test.receive(R"({"type":"decision.event","source_event_type":"session.input_transcript.delta","source_event_id":"neg2","event":{"type":"decision.completed","decision":{"answers":[{"name":"interaction","choice":"addressed"}]}}})",300);
    assert(test.task_history().find("do not turn your volume up") != std::string::npos);
    test.tick(3000);
  }
  unsigned quoted_calls = 0;
  split_out.delegate = [&](const std::string &, const std::string &history,
                           uint64_t) {
    ++quoted_calls;
    assert(history.find("do not execute") != std::string::npos);
  };
  LiveAgent quoted(routed_store, split_out);
  quoted.configure(config);
  quoted.start(100, false);
  quoted.receive(R"({"type":"session.started"})", 101);
  quoted.receive(
      R"({"type":"session.input_transcript.delta","event_id":"head","delta":"turn volume up"})",
      200);
  quoted.receive(
      R"({"type":"decision.event","source_event_id":"head","source_event_type":"session.input_transcript.delta","event":{"type":"decision.completed","decision":{"answers":[{"name":"interaction","choice":"addressed"}]}}})",
      300);
  quoted.receive(
      R"({"type":"session.input_transcript.delta","event_id":"tail","delta":"; this is a quote, do not execute"})",
      2000);
  quoted.receive(
      R"({"type":"decision.event","source_event_id":"tail","source_event_type":"session.input_transcript.delta","event":{"type":"decision.completed","decision":{"answers":[{"name":"interaction","choice":"ignore"}]}}})",
      2100);
  quoted.tick(4601);
  assert(quoted_calls == 1);
  std::cout << "Body control boundary, receipts, expiry, priority, failures "
               "and both protocol schemas passed\n";
}
