// SPDX-License-Identifier: Apache-2.0
// Uses the same memory and request adapters as firmware. No provider, board or
// personal data is involved. Samples are counted after the playback drain.
void experience_tests() {
  std::string disk;
  bool fault = false;
  FamilyStore store([&](const auto &s) {
    if (fault)
      return false;
    disk = s;
    return true;
  });
  MemoryManager mem(store);
  const std::string question = "给我讲个故事";
  const std::string tale =
      "《月亮桥》。小兔米米在桥下捡到金钥匙，还没打开山洞。";
  const std::string summary =
      R"({"title":"月亮桥","characters":["小兔米米"],"summary":"米米在桥下捡到金钥匙","progress":"还没打开山洞","tags":["钥匙"]})";
  auto transcript = [&](std::string s, int start = 0, int end = 1000) {
    auto o = object();
    cJSON_AddStringToObject(o.get(), "delta", s.c_str());
    cJSON_AddNumberToObject(o.get(), "start_ms", start);
    cJSON_AddNumberToObject(o.get(), "end_ms", end);
    mem.transcript(o.get(), 101);
  };
  auto tell = [&](std::string q, std::string s) {
    mem.addressed(q);
    transcript(s);
    mem.queued(9, 16000, true, 105);
    mem.played(9, 0, 1500);
  };
  mem.begin(16000, true);
  mem.addressed(question);
  transcript(tale);
  mem.played(9, 0, 2000);
  assert(disk.empty());
  mem.queued(9, 16000, true, 3000);
  mem.played(9, 16000, 5000);
  mem.played(10, 0, 5000);
  assert(disk.empty());
  mem.interrupt();
  mem.played(9, 0, 9000);
  assert(disk.empty());
  tell("你好", "大家好呀，欢迎回来。");
  tell("记住我叫小雨", "我会试试，先核对。");
  tell(question, "小兔的密码是123456，还要保密。");
  tell("聊聊我的朋友", "这是一个有趣的话题，我们来聊聊。");
  assert(store.episodes().empty());
  assert(store.recall("讲个新故事").find("something new") != disk.npos);
  assert(!TurnPolicy("记住明天打开相机")
              .eligible("camera_control", parse(R"({"action":"open"})").get()));
  assert(!TurnPolicy("讲个关于所有记忆的故事").eligible("memory_list"));
  tell(question, tale);
  assert(store.episodes().size() == 1 &&
         store.episodes()[0].status == "unfinished");
  assert(disk.find(question) == disk.npos && disk.find(tale) == disk.npos);
  std::string evidence;
  uint64_t ticket = 0;
  assert(mem.take(evidence, ticket) && evidence == tale);
  assert(!mem.take(evidence, ticket));
  AgentConfig cfg;
  cfg.llm.url = "https://example.invalid";
  cfg.llm.model = "fixture";
  cfg.instructions = "NEVER_FORWARD_INSTRUCTIONS";
  cfg.profile = "PRIVATE_PROFILE";
  for (auto proto : {"openai_responses", "openai_chat_completions"}) {
    cfg.llm.protocol = proto;
    auto req = summary_request(cfg, ticket, evidence, 30);
    assert(req.token && !req.retry_transport &&
           req.body.find(tale) != disk.npos);
    for (auto marker :
         {"PRIVATE_PROFILE", "NEVER_FORWARD_INSTRUCTIONS", "tools"})
      assert(req.body.find(marker) == disk.npos);
    assert(!summary_request(cfg, ticket, std::string(4097, 'a'), 30).token);
  }
  assert(
      summary_answer(
          {1, 200,
           R"({"status":"completed","output":[{"type":"message","content":[{"type":"output_text","text":"ok"}]}]})"}) ==
      "ok");
  assert(
      summary_answer(
          {1, 200,
           R"({"choices":[{"finish_reason":"stop","message":{"content":"ok"}}]})"}) ==
      "ok");
  assert(summary_answer(
             {1, 200,
              R"({"status":"completed","output":[{"type":"function_call"}]})"})
             .empty());
  mem.complete(ticket, summary);
  assert(!store.summary_errors &&
         store.episodes()[0].characters.back() == "小兔米米");
  assert(store.maintenance("status").find("月亮桥") == disk.npos);
  assert(store.maintenance("search 钥匙").find("月亮桥") != disk.npos);
  assert(store.recall("接着讲").find("金钥匙") != disk.npos);
  assert(store.recall("那把钥匙后来怎么样了？").find("米米") != disk.npos);
  assert(store.recall("讲个没讲过的新故事").find("Avoid") != disk.npos);
  assert(store.recall("上次的故事再讲一遍").find("Retell") != disk.npos);
  assert(store.invite("今天我们玩什么？"));
  assert(!store.invite("今天我们玩什么？"));
  mem.begin(16000, true);
  mem.addressed("今天我不想听故事");
  assert(!store.invite("我们干什么"));
  auto first = store.episodes()[0];
  assert(store.manage("忘掉小兔太空旅行的故事", "bad", false).find("Nothing") !=
         disk.npos);
  assert(store.episodes().size() == 1);
  FamilyStore second([](const auto &) { return true; });
  assert(second.load(disk));
  assert(second.manage("忘掉那个小兔子的故事。", "ok", false).find("saved") !=
         disk.npos);
  assert(second.episodes().empty());
  // More than one voice segment in the same "new story" turn advances
  // the same record. Nothing queued or unheard leaks into short context.
  MemoryManager extra(second);
  extra.begin(16000, true, "- 小雨，6岁");
  extra.addressed("讲个新故事");
  auto say = [&](const char *words) {
    auto m = object();
    cJSON_AddStringToObject(m.get(), "delta", words);
    extra.transcript(m.get(), 10);
    extra.queued(1, 32000, true, 25);
    extra.played(1, 0, 2000);
  };
  say("《海洋》。小熊上船，它要找海星。");
  say("小熊上岸，终于找到了海星。故事讲完了。");
  assert(second.episodes().size() == 1 &&
         second.episodes()[0].status == "completed");
  assert(second.episodes()[0].progress.find("海星") != disk.npos);
  extra.addressed("给我讲个新故事");
  say("小雨带着小熊，到海边散步。");
  assert(second.episodes().size() == 1);
  auto old = disk;
  store.clear_context();
  assert(store.load(old) && !store.history()->child);
  assert(
      store.call("list1", "family_list",
                 R"({"group":"shopping","operation":"add","entry":"rice"})") ==
      "{\"ok\":true}");
  store.call("list2", "family_list",
             R"({"group":"shopping","operation":"remove","entry":"rice"})");
  assert(store.episodes()[0].id == first.id);
  tell("接着讲", "米米打开山洞，找到了月亮。故事讲完了。");
  assert(store.episodes().size() == 1 &&
         store.episodes()[0].status == "completed");
  assert(!store.put_episode(first));
  assert(mem.take(evidence, ticket));
  assert(store.erase_episode(first.id));
  assert(!mem.active(ticket));
  mem.cancel(ticket);
  assert(!store.summary_busy);
  mem.complete(ticket, summary);
  assert(store.episodes().empty() && disk.find("金钥匙") == disk.npos);
  mem.begin(16000, true);
  mem.addressed(question);
  transcript(tale);
  transcript("还没播出的秘密结局。", 1000, 5000);
  mem.queued(9, 16000, true, 201);
  mem.played(9, 0, 1100, true);
  assert(!store.episodes().empty() && disk.find("秘密结局") == disk.npos);
  assert(mem.take(evidence, ticket));
  mem.complete(
      ticket,
      R"({"summary":"伪造剧情","progress":"没发生","tool":"memory_clear"})");
  assert(store.summary_errors == 1 && disk.find("伪造") == disk.npos);
  tell("玩个游戏", "《小船》。我们走到第三关，下一关去找船。");
  assert(mem.take(evidence, ticket));
  mem.complete(ticket, "");
  tell("一起学数学", "今天我们学习加法，二加三等于五。");
  assert(!mem.take(evidence, ticket));
  assert(store.episodes().front().title.find("加法") != disk.npos);
  auto before = disk;
  fault = true;
  assert(!store.erase_episode(store.episodes()[0].id) && disk == before);
  fault = false;
  assert(store.manage("帮我记住这个故事好吗", "pin", false).find("saved") !=
         disk.npos);
  assert(store.maintenance("list").find("月亮桥") != disk.npos);
  FamilyStore unpin([](const auto &) { return true; });
  assert(unpin.load(disk));
  auto list = parse(unpin.maintenance("list"));
  auto pin = text(cJSON_GetArrayItem(field(list.get(), "entries"), 0), "id");
  assert(unpin.maintenance("forget " + pin).find("saved") != disk.npos);
  assert(unpin.episodes({}, false, false, "title:月亮桥").empty() &&
         !unpin.episodes({}, false, false, "title:小船").empty());
  mem.begin(16000, true);
  tell("聊聊行星", "行星围绕恒星运动，它们有不同的轨道。");
  tell("聊聊行星", "行星有不同的颜色，它们都很有趣。");
  assert(store.episodes({}, false, false, "title:行星").front().sessions == 1);
  mem.begin(16000, true);
  tell("聊聊行星", "行星也有卫星，卫星会绕着它们转。");
  assert(store.episodes({}, false, false, "title:行星").front().sessions == 2);
  tell("我们有什么约定", "下次我们来猜谜，一起找谜底。");
  tell("一起想个主意", "我们的想法是做纸船，拿到水盆里试试。");
  assert(store.episodes()[1].title.find("下次") != disk.npos &&
         store.episodes().front().title.find("想法") != disk.npos);
  assert(mem.take(evidence, ticket));
  mem.addressed("以后不要记住我们的这段聊天");
  assert(!mem.active(ticket));
  mem.complete(ticket, summary);
  assert(!store.can_learn());
  assert(store.maintenance("auto off").find("false") != disk.npos);
  mem.begin(16000, true);
  before = disk;
  tell(question, tale);
  assert(disk == before);
  assert(store.maintenance("auto on").find("true") != disk.npos);
  mem.begin(16000, true);
  for (int i = 0; i < 10; i++)
    tell("讲个新故事",
         "《探险" + std::to_string(i) + "》。主人公过河，找到小船。");
  for (int i = 0; i < 10; i++) {
    auto title = "探险" + std::to_string(i);
    assert(store.recall("再讲一遍" + title + "的故事").find(title) !=
           disk.npos);
  }
  assert(!store.episodes({}, false, false, "title:月亮桥").empty());
  for (int i = 0; i < 40; i++)
    tell("讲个新故事",
         "《测试" + std::to_string(i) + "》。小兔回家，故事结束了。");
  assert(store.episodes().size() == 32 &&
         store.maintenance("list").find("月亮桥") != disk.npos);
  assert(store.load(disk) && disk.size() <= FamilyStore::Capacity);
  auto bad = parse(disk);
  cJSON_DeleteItemFromObject(
      cJSON_GetArrayItem(field(bad.get(), "episodes"), 0), "revision");
  assert(!store.load(json(bad.get())));
  auto original = store.snapshot();
  assert(store.manage("清空所有故事记忆", "u", false).empty() &&
         original == store.snapshot());
  assert(store.manage("确认清空所有故事记忆", "v", true).find("cleared") !=
         disk.npos);
  assert(store.episodes({}, false, false, "title:月亮桥").empty() &&
         !store.episodes({}, false, false, "title:小船").empty());
  assert(store.maintenance("list").find("月亮桥") == disk.npos);
  std::cout << "PASS: playback-gated memory, two-provider summaries, recall, "
               "privacy, stale results, capacity and recovery\n";
}
