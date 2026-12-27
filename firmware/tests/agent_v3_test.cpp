// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#include "pikoo_backend.hpp"
#include "agent_storage.hpp"
#include "nvs_flash.h"
#include "pikoo_plugin.hpp"
#include "pikoo_policy.hpp"
#include <cassert>
#include <iostream>
using namespace pikoo;
namespace {
void storage_tests() {
  FamilyStore store(write_family_snapshot);
  assert(init_family_store(store));
  assert(fixture::writes == 0);
  const auto empty = store.snapshot();
  fixture::fail_selector = true;
  assert(!write_family_snapshot(empty));
  fixture::fail_selector = false;
  assert(fixture::current == -1 && init_family_store(store) && store.snapshot() == empty);
  fixture::blobs.clear();
  fixture::blobs["a"] = empty; // v2 interruption without metadata
  assert(init_family_store(store) && store.snapshot() == empty);
  fixture::blobs.clear();
  assert(store.call("one", "memory_save", R"({"value":"one"})").find("mem_1") != std::string::npos);
  assert(store.call("two", "memory_save", R"({"value":"two"})").find("mem_2") != std::string::npos);
  const auto snapshot = store.snapshot();
  assert(fixture::current == 1 && fixture::blobs.at("b") == snapshot);
  fixture::fail_selector = true;
  assert(!write_family_snapshot(empty));
  fixture::fail_selector = false;
  assert(init_family_store(store) && store.snapshot() == snapshot);
  const auto writes = fixture::writes;
  fixture::blobs["b"] = empty; // Still valid JSON but the wrong committed generation.
  assert(!init_family_store(store) && !write_family_snapshot(empty));
  assert(!recover_family_snapshot("invalid") && fixture::writes == writes);
  // Even a valid inactive slot cannot silently replace a corrupt active slot.
  for (auto payload : {"", "{", R"({"version":1,"memory":[],"shopping":[],"todo":[],"calls":[],"history":[]})"}) {
    fixture::blobs["b"] = payload;
    assert(!init_family_store(store));
    assert(!import_family_snapshot(store, payload));
    assert(store.snapshot() == snapshot && fixture::writes == writes);
  }
  fixture::blobs["b"] = snapshot;
  for (int slot : {-1, 2}) {
    fixture::current = slot;
    assert(!init_family_store(store) && !write_family_snapshot(snapshot));
  }
  fixture::current = 1;
  fixture::read_error = true;
  assert(!init_family_store(store) && !write_family_snapshot(snapshot));
  fixture::read_error = false;
  FamilyStore restored(write_family_snapshot);
  assert(init_family_store(restored) && restored.snapshot() == snapshot);
  assert(fixture::writes == writes);
  fixture::blobs["b_meta"][9] ^= 1;
  assert(!init_family_store(restored));
  assert(recover_family_snapshot(snapshot));
  assert(init_family_store(restored) && restored.snapshot() == snapshot);
}

#include "memory_cases.inc"
void working_memory_test() {
  unsigned commits=0;
  FamilyStore s([&](const auto &){++commits;return false;});
  for (int i=0; i<26; ++i) assert(s.remember_turn("user","PRIVATE_"+std::to_string(i)));
  assert(cJSON_GetArraySize(s.history().get())==24);
  assert(s.snapshot().find("PRIVATE_")==std::string::npos);
  s.standby(100);
  s.expire(300099);
  assert(s.history()->child);
  s.expire(300100);
  assert(!s.history()->child && commits==0);
  assert(s.load(R"({"version":2,"sequence":0,"memory":[],"shopping":[],"todo":[],"calls":[],"history":[{"role":"user","text":"PRIVATE_OLD"}]})"));
  assert(!s.history()->child && s.snapshot().find("PRIVATE_OLD")==std::string::npos);
  assert(!TurnPolicy("记住我叫小雨").weather());
  assert(TurnPolicy("帮我记住这个故事好吗").eligible("memory_save"));
  assert(!TurnPolicy("别记住这件事").eligible("memory_save"));
}
void memory_tests() {
  std::string disk;
  bool fail = false;
  FamilyStore store([&](const std::string &value) {
    if (fail)
      return false;
    disk = value;
    return true;
  });
  assert(store.call("seed", "memory_save", R"({"value":"initial"})").find("mem_1") != disk.npos);
  auto v2 = store.snapshot();
  assert(store.load(v2));
  assert(!store.load(R"({"version":1,"memory":["test"],"todo":[],"shopping":[],"history":[],"calls":[]})"));
  assert(!store.load(R"({"version":2,"sequence":1,"memory":["broken"],"todo":[],"shopping":[],"history":[],"calls":[]})"));
  assert(!store.load("{"));
  assert(store.snapshot() == v2 && disk == v2);
  auto invoke = [&](std::string name, std::string args,
                    std::string id = "read") {
    return store.call(id, "memory_" + name, args);
  };
  assert(invoke("clear", "{}").find("confirmation_required") !=
         std::string::npos);
  auto patch =
      R"({"id":"mem_1","value":"三角龙","type":"preference","key":"favorite_dinosaur","tags":["恐龙","动物"]})";
  fail = true;
  assert(invoke("update", patch, "patch").find("storage_failed") !=
         std::string::npos);
  assert(store.snapshot() == v2);
  fail = false;
  assert(invoke("update", patch, "patch").find("mem_1") != std::string::npos);
  assert(invoke("update", patch, "patch").find("already_applied") !=
         std::string::npos);
  assert(disk.find("initial") == disk.npos && store.load(disk));
  for (int n = 2; n <= 128; ++n) {
    auto s = std::to_string(n);
    assert(invoke("save",
                  "{\"type\":\"fact\",\"value\":\"test item " + s + "\"}", s)
               .find("mem_" + std::to_string(n+1)) != s.npos);
  }
  assert(invoke("save", R"({"value":"no room"})", "full").find("memory_full") !=
         disk.npos);
  assert(store.load(disk));
  auto list = parse(invoke("search", R"({"query":"test item"})"));
  assert(cJSON_GetArraySize(field(list.get(), "entries")) == 5);
  for (std::string q : {"我最喜欢什么", "what is my favorite dinosaur", "恐龙",
                        "动物", "三角龙", "favorite_dinosaur"})
    assert(invoke("search", "{\"query\":\"" + q + "\"}").find("mem_1\"") !=
           q.npos);
  assert(invoke("forget", R"({"id":"mem_1"})", "delete").find("saved") !=
         disk.npos);
  assert(disk.find("三角龙") == disk.npos);
  assert(invoke("clear", R"({"confirmed":true})", "clear").find("saved") !=
         disk.npos);
  assert(store.load(disk));
  for (int i = 0; i < 128; ++i) {
    auto old = disk;
    std::string r =
        invoke("save", "{\"value\":\"" + std::to_string(i) + std::string(509, 'a') + "\"}",
               "large" + std::to_string(i));
    if (r.find("storage_full") != r.npos) {
      assert(old == disk && disk.size() <= FamilyStore::Capacity &&
             store.load(disk));
      return;
    }
  }
  assert(false);
}
void language_tests() {
  struct Case {
    const char *zh, *en, *tool, *argument;
  };
  const Case labels[] = {
      {"声音大一点", "a bit louder", "body_set_audio",
       R"({"mode":"delta_db","value":3})"},
      {"小声一点", "a bit quieter", "body_set_audio",
       R"({"mode":"delta_db","value":-3})"},
      {"大声很多", "much louder", "body_set_audio",
       R"({"mode":"delta_db","value":6})"},
      {"音量调到一半", "set volume to half", "body_set_audio",
       R"({"mode":"percent","value":50})"},
      {"恢复默认音量", "reset volume", "body_set_audio",
       R"({"mode":"gain_db","value":-6})"},
      {"打开屏幕", "turn on the screen", "display_power", R"({"action":"on"})"},
      {"关掉屏幕", "turn off the screen", "display_power",
       R"({"action":"off"})"},
      {"屏幕亮一点", "make it brighter", "body_set_display",
       R"({"mode":"delta_percent","value":10})"},
      {"屏幕暗一点", "make it dimmer", "body_set_display",
       R"({"mode":"delta_percent","value":-10})"},
      {"调到最低亮度", "set minimum brightness", "body_set_display",
       R"({"mode":"percent","value":5})"},
      {"打开摄像头", "open the camera", "camera_control",
       R"({"action":"open"})"},
      {"关闭相机", "close the camera", "camera_control",
       R"({"action":"close"})"},
      {"帮我拍一张", "take a photo", "camera_control",
       R"({"action":"open"})"},
      {"看看这是什么", "what is this", "camera_control",
       R"({"action":"open"})"},
      {"读一下这页书", "read this page", "camera_control",
       R"({"action":"open"})"},
      {"停一下", "stop talking", "body_perform",
       R"({"action":"stop_speaking"})"},
      {"待机", "go to sleep", "body_perform", R"({"action":"sleep"})"},
      {"休息吧", "take a rest", "body_perform", R"({"action":"sleep"})"},
      {"关闭麦克风", "mute microphone", "body_perform",
       R"({"action":"mute_microphone"})"},
      {"眨眨眼", "blink", "body_perform", R"({"action":"blink"})"},
      {"笑一下", "smile", "body_perform", R"({"action":"happy"})"},
      {"关掉待机灯", "turn off idle light", "rgb_control",
       R"({"idle_percent":0})"},
      {"记住我喜欢猫", "remember that I like cats", "memory_save",
       R"({"value":"cats"})"},
      {"更新我的偏好", "update my preference", "memory_update",
       R"({"id":"mem_1","value":"cats"})"},
      {"删掉这条记忆", "forget this memory", "memory_forget",
       R"({"id":"mem_1"})"}};
  unsigned count = 0;
  for (auto &label : labels) {
    auto args = parse(label.argument);
    assert(args);
    for (int en = 0; en <= 1; ++en) {
      std::string base = en ? label.en : label.zh;
      for (auto prefix :
           en ? std::vector<std::string>{"", "please ", "Pikoo, ", "could you ",
                                         "don't ", "if you ", "they said ",
                                         "translate "}
              : std::vector<std::string>{"", "请", "Pikoo，", "麻烦你", "不要",
                                         "如果", "他说", "翻译"}) {
        bool allow = count % 8 < 4;
        TurnPolicy turn(prefix + base);
        assert(turn.eligible(label.tool, args.get()) == allow);
        if (allow)
          assert(turn.eligible(label.tool));
        ++count;
      }
    }
  }
  assert(count == 400);
  auto upload = parse(R"({"action":"send"})");
  assert(
      !TurnPolicy("帮我拍一张并发送").eligible("camera_control", upload.get()));
  assert(
      !TurnPolicy("帮我拍一张并发送")
           .eligible("camera_control", parse(R"({"action":"capture"})").get()));
  for (auto question : {"我的购物清单里有什么", "待办清单有哪些", "what is in my shopping list?"}) {
    const TurnPolicy turn(question);
    assert(turn.eligible("family_list"));
    assert(turn.eligible("family_list", parse(R"({"operation":"list"})").get()));
    assert(!turn.eligible("family_list", parse(R"({"group":"shopping","operation":"add","entry":"rice"})").get()));
  }
  auto todo = parse(R"({"group":"todo","operation":"add","entry":"带水杯"})");
  assert(TurnPolicy("请把带水杯加入待办清单").eligible("family_list", todo.get()));
  for (auto denied : {"把带水杯加入购物清单", "待办清单加入带水杯子", "别把带水杯加入待办清单",
                      "如果把带水杯加入待办清单", "他说把带水杯加入待办清单"})
    assert(!TurnPolicy(denied).eligible("family_list", todo.get()));
  const TurnPolicy lens("相机打开了吗");
  assert(lens.eligible("camera_control"));
  assert(lens.eligible("camera_control", parse(R"({"action":"status"})").get()));
  assert(!lens.eligible("camera_control", parse(R"({"action":"open"})").get()));
  assert(!TurnPolicy("Turn up the speaker").eligible("unregistered_action"));
  assert(!TurnPolicy("清空记忆").eligible("memory_clear"));
  assert(TurnPolicy("确认清空记忆").eligible("memory_clear"));
  assert(clock_local("Asia/Shanghai", 1704067200) ==
         "2024-01-01 08:00:00 Monday");
  assert(clock_local("UTC-05:30", 1704067200, 1) ==
         "2024-01-01 18:30:00 Monday");
  assert(clock_local("UTC+15:00", 1704067200).empty() &&
         clock_local("UTC", 0).empty());
}
void asynchronous() {
  std::atomic<bool> enabled{true};
  Plugin plugin{"camera", true, enabled, [] { return PluginState::Ready; }};
  CapabilityRegistry caps;
  Capability c{"camera",
               "local",
               R"(["open"])",
               "[]",
               [&] { return plugin_state_name(plugin.state()); },
               "NO UPLOAD",
               &plugin};
  assert(caps.register_capability(c) && !caps.register_capability(c));
  assert(caps.skills() == "\nNO UPLOAD");
  enabled = false;
  assert(caps.skills().empty() &&
         caps.snapshot(true).find("camera") == std::string::npos);
  enabled = true;
  FamilyStore store([](const std::string &) { return true; });
  HttpRequest req;
  BackendAgent b(
      store, [&](HttpRequest r) { req = std::move(r); }, [](auto, auto) {});
  AgentConfig cfg;
  cfg.llm.url = "https://service.invalid/v1/responses";
  cfg.llm.protocol = "openai_responses";
  cfg.search_enabled = true;
  cfg.search.protocol = "tavily";
  cfg.search.url = "https://search.invalid/";
  b.configure(cfg);
  assert(b.register_search_tools([] { return true; }));
  b.protect(true);
  ToolTask ticket;
  int ran = 0;
  assert(register_async_tool(
      b, R"({"type":"function","name":"camera_control","parameters":{}})",
      [&] { return enabled.load(); }, 500,
      [&](ToolTask t, const PluginCall &) {
        ++ran;
        ticket = t;
      }));
  auto call = [&](std::string user) {
    b.start("job",
            "[{\"role\":\"user\",\"content\":[{\"type\":\"input_text\","
            "\"text\":\"" +
                user + "\"}]}]",
            10);
    b.complete(
        {req.token, 200,
         R"({"status":"completed","output":[{"type":"function_call","call_id":"test","name":"camera_control","arguments":"{\"action\":\"open\"}"}]})"},
        20);
  };
  call("open camera");
  auto old = ticket;
  assert(ran == 1 && ticket.active(b));
  b.cancel();
  call("open camera");
  assert(ran == 2 && !complete_tool(b, old, "{}", 21));
  assert(complete_tool(b, ticket, "{}", 22) &&
         !complete_tool(b, ticket, "{}", 23));
  call("open camera");
  assert(complete_tool(b, ticket, "{}", 521) &&
         req.body.find("timeout") != req.body.npos);
  call("open camera");
  assert(cancel_tool(b, ticket, 24) && !complete_tool(b, ticket, "{}", 25));
  call("do not open camera");
  assert(ran == 4 && req.body.find("permission_denied") != req.body.npos);
  enabled = false;
  call("open camera");
  assert(ran == 4);
  b.start(
      "job",
      R"([{"role":"user","content":[{"type":"input_text","text":"明天北京下雨吗"}]}])",
      10);
  b.complete(
      {req.token, 200,
       R"({"status":"completed","output":[{"type":"function_call","call_id":"weather","name":"weather_forecast","arguments":"{\"city\":\"北京\",\"days\":1}"}]})"},
      20);
  assert(req.deadline == 28020 && req.purpose == HttpPurpose::Search);
  assert(req.url == cfg.search.url && req.body.find("北京") != req.body.npos);
  b.complete({req.token, 200, R"({"results":[]})"}, 30);
  assert(req.body.find("weather_unverified") != req.body.npos);
  auto search_deadline = [&](bool proxied, uint64_t at) {
    cfg.network.proxy_url = proxied ? "https://proxy.invalid" : "";
    b.configure(cfg);
    assert(b.register_search_tools([] { return true; }));
    b.protect(true);
    b.start("lookup",
            R"([{"role":"user","content":[{"type":"input_text","text":"Search for Jupiter"}]}])",
            100);
    assert(req.purpose == HttpPurpose::Backend && req.deadline == 30100);
    b.complete({req.token, 200,
                R"({"status":"completed","output":[{"type":"function_call","call_id":"planet","name":"web_search","arguments":"{\"query\":\"Jupiter\"}"}]})"},
               at);
    assert(req.purpose == HttpPurpose::Search && !req.retry_transport);
    return req.deadline;
  };
  assert(search_deadline(false, 200) == 8200);
  assert(search_deadline(true, 200) == 18200);
  assert(search_deadline(true, 10000) == 24100);
  assert(search_deadline(true, 27000) == 30100);
  assert(search_deadline(true, 200) == 18200);
  b.complete({req.token, 0, {}}, 18200);
  assert(req.purpose == HttpPurpose::Backend && req.deadline == 30100 &&
         req.body.find("search_unavailable") != req.body.npos);
  b.cancel();
  cfg.search = {"deepseek", DeepSeekSearchUrl, "fixture-search", ""};
  cfg.search_direct = true;
  assert(search_deadline(true, 200) == 8200 && req.direct_search);
  b.complete({req.token, 200, R"({"type":"text","results":[]})"}, 400);
  assert(!req.direct_search && req.purpose == HttpPurpose::Backend &&
         req.url == cfg.llm.url && req.authorization != "Bearer fixture-search");
  b.cancel();
}
} // namespace
static void wifi_storage() {
  using namespace pikoo;
  using namespace fixture;
  blobs.clear();
  blobs["config"] = R"({"version":1,"agent":{"name":"P","language":"en"},"wifi":{"ssid":"old","password":"fixture1"}})";
  AgentConfig c;
  failed_key="config";
  assert(load_agent_config(c) && c.networks.size()==1 && !save_wifi_profiles({}));
  failed_key.clear();
  assert(load_agent_config(c) && c.name=="P" && c.networks[0].ssid=="old");
  auto saved = blobs["config"];
  assert(saved.find("fixture1")==std::string::npos);
  assert(save_wifi_profiles({{"test","fixture2"},{"old","fixture1"}}));
  assert(blobs["config"]==saved && load_agent_config(c) && c.networks.size()==2);
  failed_key="wifi0";
  assert(!save_wifi_profiles({}) && load_agent_config(c) && c.networks.size()==2);
  failed_key="config";
  assert(!provision_agent(R"({"version":1,"wifi":{"networks":[]}})"));
  assert(load_agent_config(c) && c.networks.size()==2);
  failed_key.clear();
  assert(provision_agent(R"({"version":1,"wifi":{"ssid":"old","password":"fixture3"}})"));
  assert(!save_wifi_profiles({}) && load_agent_config(c) && c.networks.size()==2);
  assert(c.networks.front().password=="fixture3");
  assert(provision_agent(R"({"version":1})") && load_agent_config(c) && c.networks.size()==2);
  WifiProfiles full;
  for (size_t i = 0; i < MaxNetworks; ++i)
    full.push_back({std::to_string(i), ""});
  assert(save_wifi_profiles(full));
  // An untested single USB credential must not evict a working network.
  assert(!provision_agent(R"({"version":1,"wifi":{"ssid":"extra","password":""}})"));
  assert(load_agent_config(c) && c.networks.size() == MaxNetworks);
  for (size_t i = 0; i < MaxNetworks; ++i)
    assert(c.networks[i].ssid == full[i].ssid);
  assert(save_wifi_profiles({}) && load_agent_config(c) && c.networks.empty());
  assert(!provision_agent(R"({"version":1,"_wifi_slot":0})"));
  assert(!provision_agent(R"({"version":1,"wifi":{"networks":[{"ssid":"a","password":""},{"ssid":"a","password":""}]}})"));
  blobs["wifi1"]=blobs["wifi0"];
  blobs["wifi0"]="corrupt";
  assert(load_agent_config(c) && c.networks.empty() && !save_wifi_profiles({}));
  assert(provision_agent(R"({"version":1,"wifi":{"networks":[]}})"));
  assert(forget_agent_credentials() && blobs.empty() && !load_agent_config(c));
  // The board may be the only place holding a private household profile.
  assert(provision_agent(R"({"version":1,"agent":{"name":"P","language":"en","city":"Town","country":"Land","timezone":"UTC-05:00","profile":"PRIVATE"},"wifi":{"ssid":"old","password":"fixture1"}})"));
  auto overlay = R"({"version":1,"_keep_agent_defaults":true,"agent":{"name":"Pikoo","language":"zh-CN","pronunciation":"pī kū","pronunciation_en":"PEE-koo"}})";
  failed_key="config";
  assert(!provision_agent(overlay));
  failed_key.clear();
  assert(load_agent_config(c) && c.name=="P" && c.profile=="PRIVATE");
  assert(provision_agent(overlay) && load_agent_config(c));
  assert(c.profile=="PRIVATE" && c.city=="Town" && c.country=="Land" &&
         c.timezone=="UTC-05:00" && c.networks.front().ssid=="old");
  assert(c.pronunciation=="pī kū" && c.pronunciation_en=="PEE-koo");
  assert(blobs["config"].find("_keep_agent_defaults")==std::string::npos);
  assert(!provision_agent(R"({"version":1,"_keep_agent_defaults":"true"})"));
  assert(provision_agent(R"({"version":1,"_keep_agent_defaults":true,"agent":{"name":"Pikoo","language":"zh-CN","city":"","country":"New","profile":""}})"));
  assert(load_agent_config(c) && c.city.empty() && c.profile.empty() && c.country=="New");
  assert(provision_agent(R"({"version":1})") && load_agent_config(c) && c.country.empty());
  assert(forget_agent_credentials() && blobs.empty());
  const auto edit = R"({"agent_patch":{"pronunciation":"pī kū","language":"zh-CN"}})";
  assert(!decode_config(edit, c, saved) && !provision_agent(edit));
  assert(provision_agent(R"({"version":1,"agent":{"name":"Pikoo","language":"en","max_volume_db":-8,"city":"City","profile":"HIDDEN"},"wifi":{"ssid":"old","password":"fixture1"},"live":{"url":"wss://fixture.invalid/live","model":"m","api_key":"fixture_key"},"network":{"proxy_url":"https://proxy.invalid"}})"));
  auto prior = blobs;
  for (auto bad : {R"({"agent_patch":{"api_key":"x"}})", R"({"agent_patch":{}})",
                   R"({"agent_patch":{"city":"one","city":"two"}})",
                   R"({"agent_patch":{"profile":""}})", R"({"agent_patch":{"timezone":"UTC+18:00"}})",
                   R"({"agent_patch":{"city":"Place"},"version":1})"})
    assert(!provision_agent(bad) && blobs == prior);
  failed_key="config";
  assert(!provision_agent(edit) && blobs==prior);
  failed_key.clear();
  assert(provision_agent(edit) && load_agent_config(c));
  prior["config"]=blobs["config"];
  assert(blobs==prior && c.pronunciation=="pī kū" && c.language=="zh-CN");
  assert(c.profile=="HIDDEN" && c.city=="City" && c.max_volume_db==-8 &&
         c.live.api_key=="fixture_key" && c.network.proxy_url=="https://proxy.invalid" &&
         c.networks.size()==1 && c.networks.front().password=="fixture1");
  const auto search_edit = R"({"search_patch":{"protocol":"deepseek","direct":true,"url":"https://api.deepseek.com/v1/tools/search","api_key":"fixture-search"}})";
  for (auto bad : {R"({"search_patch":{"url":"https://other.invalid/"}})",
                   R"({"search_patch":{"protocol":"deepseek","direct":true,"url":"https://api.deepseek.com/v1/tools/search","api_key":"fixture_key"}})",
                   R"({"search_patch":{"enabled":false}})",
                   R"({"search_patch":{"url":"https://other.invalid/","api_key":"x","protocol":"tavily","network":{}}})",
                   R"({"search_patch":{"url":"https://other.invalid/","api_key":"x","protocol":"tavily"},"version":1})"})
    assert(!provision_agent(bad) && blobs == prior);
  failed_key = "config";
  assert(!provision_agent(search_edit) && blobs == prior);
  failed_key.clear();
  assert(provision_agent(search_edit) && load_agent_config(c));
  prior["config"] = blobs["config"];
  assert(blobs == prior && c.search_direct && c.search_enabled && c.search.url == DeepSeekSearchUrl &&
         c.search.api_key == "fixture-search" && c.live.api_key == "fixture_key" &&
         c.network.proxy_url == "https://proxy.invalid" && c.profile == "HIDDEN" &&
         c.networks.size() == 1 && c.networks[0].password == "fixture1");
  assert(provision_agent(R"({"search_patch":{"protocol":"tavily","url":"https://search.invalid/","api_key":"other"}})"));
  assert(load_agent_config(c) && !c.search_direct && c.search.api_key == "other");
  assert(forget_agent_credentials() && blobs.empty());
}

int main() {
  language_tests();
  storage_tests();
  experience_tests();
  working_memory_test();
  memory_tests();
  asynchronous();
  wifi_storage();
  std::cout << "PASS Agent 3.0: 400 bilingual policy fixtures (not live model "
               "scores), storage, weather and task cancellation\n";
}
