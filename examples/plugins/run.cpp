// SPDX-License-Identifier: Apache-2.0
// Exercise the real Agent with scripted provider responses. No network or device.
#include "simulator/plugin_host.hpp"
#include <cassert>
#include <iostream>

using namespace pikoo;
int main() {
  FamilyStore store([](const auto &) { return true; });
  HttpRequest request;
  BackendAgent agent(store, [&](HttpRequest r) { request = std::move(r); },
                     [](auto, auto) {});
  sim::PluginHost host(agent);
  AgentConfig config;
  config.llm = {"openai_responses", "https://fixture.invalid/responses", "", "demo"};
  config.live.url = "wss://fixture.invalid/live";
  config.max_volume_db = -4;
  assert(host.configure(config));
  auto start = [&](const std::string &user) {
    request = {};
    agent.start("example", R"([{"role":"user","content":")" + user + R"("}])", 100);
    assert(request.token);
  };
  auto call = [&](const char *name, const char *args) {
    auto item = object();
    cJSON_AddStringToObject(item.get(), "type", "function_call");
    cJSON_AddStringToObject(item.get(), "name", name);
    cJSON_AddStringToObject(item.get(), "arguments", args);
    cJSON_AddStringToObject(item.get(), "call_id", "demo");
    auto token = request.token;
    request = {};
    sim::PluginHost::now = 110;
    agent.complete({token, 200, R"({"status":"completed","output":[)" +
                                     json(item.get()) + "]}"}, 110);
  };
  auto receipt = [&] {
    auto msg = parse(request.body);
    auto input = field(msg.get(), "input");
    auto result = cJSON_GetArrayItem(input, cJSON_GetArraySize(input) - 1);
    assert(text(result, "type") == "function_call_output");
    return parse(text(result, "output"));
  };

  assert(agent.tools().size() == 2);
  assert(agent.tools().contains("camera_control"));
  assert(agent.tools().contains("body_set_audio"));
  start("大声一点");
  assert(request.body.find("# Example speaker") != std::string::npos);
  call("body_set_audio", R"({"mode":"delta_db","value":3})");
  auto gain = receipt();
  assert(cJSON_IsTrue(field(gain.get(), "applied")) &&
         cJSON_IsTrue(field(gain.get(), "saved")) &&
         field(gain.get(), "gain_db")->valueint == -4);
  std::cout << "volume " << json(gain.get()) << '\n';

  start("Open the camera");
  assert(request.body.find("# Example viewfinder") != std::string::npos);
  call("camera_control", R"({"action":"open"})");
  assert(!request.token);
  host.tick(125);
  auto view = receipt();
  assert(text(view.get(), "state") == "preview");
  std::cout << "camera " << json(view.get()) << '\n';

  start("不要打开相机");
  call("camera_control", R"({"action":"open"})");
  assert(text(receipt().get(), "error") == "permission_denied");
  start("Close the camera");
  call("camera_control", R"({"action":"close"})");
  agent.cancel();
  host.tick(125);
  assert(!request.token);
  start("关闭相机");
  call("camera_control", R"({"action":"close"})");
  host.tick(6610);
  assert(text(receipt().get(), "error") == "timeout");
  std::cout << "PASS: authorization, cancellation and timeout\n";
}
