// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
namespace {
std::string trim_note(const std::string &s) {
  auto first = s.find_first_not_of(" \t\n\r");
  return first == s.npos
             ? ""
             : s.substr(first, s.find_last_not_of(" \t\n\r") - first + 1);
}
bool complete_sentence(const std::string &s) {
  for (std::string suffix : {"。", "！", "？", ".", "!", "?"})
    if (s.size() >= suffix.size() &&
        s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0)
      return true;
  return false;
}
std::vector<std::string> clauses(std::string s) {
  for (std::string sep :
       {"。", "！", "？", "，", "；", "!", "?", ".", ",", ";", "\n"}) {
    size_t i = 0;
    while ((i = s.find(sep, i)) != s.npos)
      s.replace(i, sep.size(), "\n"), ++i;
  }
  std::vector<std::string> out;
  size_t at = 0;
  while (at < s.size() && out.size() < 96) {
    auto end = s.find('\n', at);
    auto part = trim_note(s.substr(at, end - at));
    if (!part.empty())
      out.push_back(part);
    if (end == s.npos)
      break;
    at = end + 1;
  }
  return out;
}
std::string quoted_title(const std::string &s) {
  auto i = s.find("《");
  auto end = s.find("》", i);
  if (i == s.npos || end == s.npos || end <= i + 3 || end - i - 3 > 96)
    return {};
  return s.substr(i + 3, end - i - 3);
}
// A deterministic fallback only stores short event clauses and a label.
// Never copy an entire turn into the snapshot, even when inference is down.
std::string local_title(const std::string &s,
                        const std::vector<std::string> &parts) {
  auto name = quoted_title(s);
  if (!name.empty())
    return name;
  if (parts.empty())
    return {};
  auto first = parts.front();
  for (std::string prefix : {"从前有一只", "从前有一个", "从前", "今天我们学习",
                             "我们来玩", "我们来讲"})
    if (!first.rfind(prefix, 0))
      first.erase(0, prefix.size());
  for (std::string word : {"在", "发现", "来到", "拿到", "捡到", "遇到",
                           " went ", " found ", " was "}) {
    auto i = first.find(word);
    if (i >= 6 && i != first.npos) {
      first.resize(i);
      break;
    }
  }
  return clip_utf8(first, 36);
}
} // namespace

void MemoryManager::begin(unsigned rate, bool enabled,
                          const std::string &profile) {
  stop();
  store_.begin_session();
  enabled_ = enabled;
  rate_ = rate == 24000 ? 24000 : 16000;
  requests_ = 0;
  epoch_ = UINT32_MAX;
  queued_ = 0;
  last_id_.clear();
  seen_.clear();
  private_names_.clear();
  // Apply the same name boundary to Markdown lists and plain JSON lines.
  for (size_t i = 0; i < profile.size();) {
    auto end = profile.find('\n', i);
    auto line = trim_note(profile.substr(i, end - i));
    if (!line.empty() && (line[0] == '-' || line[0] == '*'))
      line.erase(0, 1);
    for (auto sep : {"，", ",", "：", ":", "（", "("}) {
      auto split = line.find(sep);
      if (split != line.npos)
        line.resize(split);
    }
    line = trim_note(line);
    if (!line.empty() && line.size() <= 96)
      private_names_.push_back(lower_ascii(line));
    if (end == profile.npos)
      break;
    i = end + 1;
  }
}
void MemoryManager::reset_turn() {
  parts_.clear();
  bytes_ = 0;
  first_ = voiced_end_ = last_at_ = start_ms_ = last_ms_ = 0;
  timing_ = true;
}
void MemoryManager::abandon() {
  store_.summary_busy = false;
  ticket_ = 0;
  evidence_.clear();
  draft_ = {};
}
void MemoryManager::interrupt() {
  addressed_ = false;
  reset_turn();
  question_.clear();
}
void MemoryManager::stop() {
  interrupt();
  abandon();
  enabled_ = false;
}
void MemoryManager::addressed(const std::string &user) {
  if (!enabled_)
    return;
  turn_revision_ = store_.revision();
  part_id_.clear();
  TurnPolicy t(user);
  if (declines(t))
    store_.invite(user);
  if (no_learning(t)) {
    store_.block_learning();
    abandon();
  }
  reset_turn();
  question_.clear();
  addressed_ = !user.empty() && !no_learning(t);
  if (store_.can_learn() && !declines(t) && !invitation(t) &&
      safe_topic(user) && t.save_text().empty() &&
      !t.has({"记住", "记忆", "删除", "忘记", "忘掉", "清空", "讲完了", "回顾",
              "讲了什么", "讲过什么", "哪些故事", "forget ", "delete ",
              "remember ", "what did"}))
    question_ = user;
}
void MemoryManager::queued(uint32_t epoch, size_t samples, bool voiced,
                           uint64_t now) {
  if (!enabled_)
    return;
  if (epoch_ != epoch) {
    if (epoch_ != UINT32_MAX && voiced_end_)
      interrupt();
    queued_ = 0;
    epoch_ = epoch;
  }
  queued_ += samples;
  if (!voiced || !addressed_)
    return;
  if (!voiced_end_)
    first_ = queued_ - samples;
  voiced_end_ = queued_;
  last_at_ = now;
}
void MemoryManager::transcript(const cJSON *event, uint64_t now) {
  if (!enabled_ || !addressed_)
    return;
  auto delta = text(event, "delta");
  if (delta.empty())
    return;
  if (bytes_ + delta.size() > 16384 || parts_.size() >= 512) {
    interrupt();
    return;
  }
  auto a = field(event, "start_ms"), b = field(event, "end_ms");
  if (!cJSON_IsNumber(a) || !cJSON_IsNumber(b) || a->valuedouble < 0 ||
      b->valuedouble > 4102444800000.0 || b->valuedouble <= a->valuedouble ||
      b->valuedouble < last_ms_ ||
      (!parts_.empty() && a->valuedouble < start_ms_))
    timing_ = false;
  if (timing_) {
    if (parts_.empty())
      start_ms_ = uint64_t(a->valuedouble);
    last_ms_ = uint64_t(b->valuedouble);
  }
  bytes_ += delta.size();
  last_at_ = now;
  parts_.push_back({std::move(delta), last_ms_});
}
void MemoryManager::played(uint32_t epoch, size_t pending, uint64_t now,
                           bool closing) {
  if (!enabled_ || !voiced_end_ || parts_.empty() || epoch != epoch_ ||
      queued_ < pending || now < last_at_)
    return;
  // Live is continuous, including silence. Only count samples drained on
  // this generation. Queued speech and failed writes cannot advance progress.
  auto through = queued_ - pending;
  if ((through < voiced_end_ && !(closing && timing_)) || through <= first_ ||
      (!closing && now - last_at_ < 1200))
    return;
  // Subsequent silence cannot turn a truncated response into spoken audio.
  auto elapsed = (std::min(through, voiced_end_) - first_) * 1000 / rate_;
  std::string spoken;
  bool partial = through < voiced_end_;
  for (auto &p : parts_) {
    if (timing_ && p.end - start_ms_ > elapsed) {
      partial = true;
      break;
    }
    spoken += p.text;
  }
  if (spoken.empty() || (partial && !closing) ||
      ((!timing_ || partial || closing) &&
       !complete_sentence(trim_note(spoken))))
    return;
  if (!timing_ &&
      (closing || elapsed < std::max<size_t>(300, spoken.size() * 12) ||
       now - last_at_ < 1200))
    return;
  // Unplayed transcripts must never enter follow-up context, even in RAM.
  if (turn_revision_ == store_.revision()) {
    for (size_t pos = 0; pos < spoken.size();) {
      size_t n = std::min(MaxText, spoken.size() - pos);
      while (n && pos + n < spoken.size() &&
             (uint8_t(spoken[pos + n]) & 192) == 128)
        --n;
      if (!n)
        break;
      store_.remember_turn("assistant", spoken.substr(pos, n));
      pos += n;
    }
    if (!question_.empty() && store_.can_learn())
      checkpoint(spoken, partial);
  }
  reset_turn();
}
void MemoryManager::checkpoint(const std::string &spoken, bool partial) {
  if (!safe_topic(spoken) || spoken.size() < 12 ||
      turn_revision_ != store_.revision())
    return;
  TurnPolicy q(question_), answer(spoken);
  for (const auto &private_name : private_names_)
    if (mentioned(q.user, private_name) || mentioned(answer.user, private_name))
      return;
  auto kind = episode_type(q);
  if (kind.empty() &&
      answer.has({"下次我们", "我答应", "next time we", "i promise"}))
    kind = "promise";
  if (kind.empty() && answer.has({"我们决定", "我们的想法", "一起想的",
                                  "we decided", "our idea"}))
    kind = "idea";
  if (kind.empty() && q.has({"聊聊", "谈谈", "tell me about", "let's discuss"}))
    kind = "topic";
  if (q.has({"上次", "之前", "昨天", "last time", "yesterday"}) &&
      !resume_request(q) && !q.has({"再讲", "再听", "again"}))
    return;
  if (kind.empty() && resume_request(q)) {
    int best = -1;
    for (const auto &previous : store_.episodes()) {
      if (previous.status == "completed")
        continue;
      int score = topic_score(previous, q.user);
      if (score > best) {
        kind = previous.type;
        best = score;
      }
    }
  }
  if (kind.empty() ||
      answer.has({"不知道上次", "还没有记录", "请告诉我", "想听哪个",
                  "要不要继续", "which story", "don't remember", "no verified",
                  "要不要接着", "你想听", "which one"}))
    return;
  auto events = clauses(spoken);
  if (events.empty())
    return;
  auto title = local_title(spoken, events);
  if (kind == "topic") {
    auto topics = clauses(question_);
    if (topics.empty())
      return;
    title = topics.back();
    for (std::string prefix : {"聊聊", "谈谈", "tell me about "})
      if (!title.rfind(prefix, 0))
        title.erase(0, prefix.size());
    if (TurnPolicy(title).has({"我", "你", "他", "她", "朋友", "同学", "my ",
                               "your ", "our ", "his ", "her ", "me ", "us ",
                               "i ", "we "}) ||
        title.empty() || title.size() > 48)
      return;
  }
  if (title.empty() || title == spoken)
    return;
  Episode e;
  auto entries = store_.episodes(kind);
  if (!part_id_.empty()) {
    for (const auto &item : entries)
      if (item.id == part_id_)
        e = item;
    if (e.id.empty() || e.status == "completed")
      return;
  } else if (resume_request(q) && !fresh_story(q)) {
    int best = -1;
    for (auto &item : entries) {
      if (item.status == "completed")
        continue;
      auto score = topic_score(item, q.user);
      if (score > best) {
        best = score;
        e = item;
      }
    }
  } else if (!fresh_story(q)) {
    for (auto &item : entries)
      if (item.title == title &&
          (kind != "story" || !quoted_title(spoken).empty() ||
           item.id == last_id_)) {
        e = item;
        break;
      }
  }
  e.type = kind;
  if (e.id.empty())
    e.title = title;
  else if (!seen_.count(e.id))
    ++e.sessions;
  if (kind != "topic") {
    if (e.summary.empty() && events.size() > 1) {
      // A leading book title / greeting is not a plot point.
      for (const auto &event : events) {
        if (event == e.title ||
            (!quoted_title(event).empty() &&
             event.size() <= e.title.size() + 12) ||
            one_of(event, {"好的", "好呀", "当然可以", "从前", "Sure",
                           "Once upon a time"}))
          continue;
        e.summary = clip_utf8(event, 144);
        break;
      }
    }
    auto tail = events.back();
    if (one_of(tail,
               {"故事讲完了", "故事结束了", "全剧终", "The end", "the end"}) &&
        events.size() > 1)
      tail = events[events.size() - 2];
    if (tail != e.title && tail.size() < spoken.size() &&
        (events.size() > 1 || tail.size() > e.title.size()))
      e.progress = clip_utf8(tail, 156);
    if (e.summary == e.progress)
      e.summary.clear();
  }
  if (e.type == "story" && e.characters.empty()) {
    for (std::string animal :
         {"小兔", "小猫", "小狗", "小熊", "小狐狸", "小松鼠", "小鹿"}) {
      if (spoken.find(animal) != spoken.npos)
        e.characters.push_back(animal);
      if (e.characters.size() == 4)
        break;
    }
  }
  if (e.tags.empty())
    e.tags.push_back(clip_utf8(e.title, 48));
  if (kind == "topic" || kind == "idea" ||
      (kind == "lesson" &&
       !answer.has({"下次", "下一节", "next time", "next lesson"})))
    e.status = "completed";
  else if (!partial &&
           answer.has({"故事讲完了", "故事结束了", "故事到这里就结束", "大结局",
                       "游戏结束", "任务完成", "the end", "game over",
                       "end of the story"}))
    e.status = "completed";
  else
    e.status =
        (e.progress.empty() && e.summary.empty()) ? "unknown" : "unfinished";
  if (!store_.put_episode(e))
    return;
  turn_revision_ = store_.revision();
  part_id_ = last_id_ = e.id;
  store_.focus(e.id);
  seen_.insert(e.id);
  abandon();
  if (requests_ < 2 && kind != "topic") {
    draft_ = e;
    generation_ = store_.revision();
    evidence_ = clip_utf8(spoken, 4096);
    if (spoken.size() > 4096) {
      size_t pos = spoken.size() - 1980;
      while (pos < spoken.size() && (uint8_t(spoken[pos]) & 192) == 128)
        ++pos;
      evidence_ = clip_utf8(spoken, 2000) + "\n…\n" + spoken.substr(pos);
    }
  }
}
bool MemoryManager::active(uint64_t ticket) const {
  return ticket && ticket_ == ticket && generation_ == store_.revision() &&
         enabled_ && store_.can_learn();
}
bool MemoryManager::take(std::string &value, uint64_t &token) {
  if (ticket_ || evidence_.empty() || !enabled_ || requests_ >= 2 ||
      generation_ != store_.revision() || !store_.can_learn())
    return false;
  value = evidence_;
  token = ticket_ = ++next_ticket_;
  ++requests_;
  ++store_.summaries;
  store_.summary_busy = true;
  return true;
}
void MemoryManager::complete(uint64_t token, const std::string &answer) {
  if (!active(token)) {
    cancel(token);
    return;
  }
  auto a = answer.size() <= 2048 ? parse(answer) : parse("");
  auto extract = [&](const std::string &s, size_t max) {
    return !s.empty() && s.size() <= max && s.size() < evidence_.size() &&
           evidence_.find(s) != s.npos && safe_topic(s);
  };
  bool ok = cJSON_IsObject(a.get());
  for (auto item = a ? a->child : nullptr; item; item = item->next)
    if (!item->string || !one_of(item->string, {"title", "characters",
                                                "summary", "progress", "tags"}))
      ok = false;
  auto summary = text(a.get(), "summary"), progress = text(a.get(), "progress");
  if (!extract(summary, 240) || !extract(progress, 144))
    ok = false;
  auto update = draft_;
  if (ok) {
    if (extract(text(a.get(), "title"), 96) && update.revision == 1)
      update.title = text(a.get(), "title");
    update.summary = summary;
    update.progress = progress;
    for (auto k : {"characters", "tags"}) {
      auto values = field(a.get(), k);
      if (!values)
        continue;
      if (!string_array(values, 6)) {
        ok = false;
        break;
      }
      auto &dest = std::string(k) == "tags" ? update.tags : update.characters;
      for (auto v = values->child; v; v = v->next) {
        if (!extract(v->valuestring, 48)) {
          ok = false;
          break;
        }
        if (dest.size() < 6 &&
            std::find(dest.begin(), dest.end(), v->valuestring) == dest.end())
          dest.emplace_back(v->valuestring);
      }
    }
  }
  if (!ok || !store_.put_episode(update))
    ++store_.summary_errors;
  else
    turn_revision_ = store_.revision();
  abandon();
}
