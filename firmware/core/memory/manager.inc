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
    line = trim_note(line);
    // A local-only row is excluded from recall. Also suppress automatic
    // summaries of turns that repeat any of its individual private terms.
    if (line.rfind("仅本机，", 0) == 0) {
      size_t start = sizeof("仅本机，") - 1;
      while (start < line.size()) {
        auto next = line.find("，", start);
        auto term = trim_note(line.substr(start, next - start));
        if (!term.empty()) private_names_.push_back(lower_ascii(term));
        if (next == line.npos) break;
        start = next + sizeof("，") - 1;
      }
      line.clear();
    }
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
void MemoryManager::clear_photo_target() {
  ++photo_epoch_;
  photo_turn_=false;
  std::lock_guard<std::mutex> lock(photo_mutex_);
  photo_target_.reset();
}
void MemoryManager::select_photo_target(const std::string &id, unsigned revision) {
  if (!links_ || !photo_turn_ || !revision || id.empty() || !store_.can_learn()) return;
  auto target=std::make_shared<PhotoTarget>(PhotoTarget{id,revision,turn_number_,store_.photo_policy()});
  std::lock_guard<std::mutex> lock(photo_mutex_);
  photo_target_=std::move(target);
}
void MemoryManager::interrupt() {
  clear_photo_target();
  addressed_ = false;
  reset_turn();
  question_.clear();
}
void MemoryManager::stop() {
  ++turn_number_;
  interrupt();
  abandon();
  enabled_ = false;
}
void MemoryManager::addressed(const std::string &user) {
  clear_photo_target();
  ++turn_number_;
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
              "讲了什么", "讲过什么", "哪些", "forget ", "delete ", "remember ",
              "what did"}))
    question_ = user;
  if (!links_ || question_.empty()) return;
  photo_turn_=true;
  if (!resume_request(t) || fresh_task(t) || t.negative() || photo_recall(t)) return;
  // No network, no learning request, and no most-recent/focus shortcut.
  // Read on the storage worker. Until it confirms a match a tap only files.
  auto target=std::make_shared<Episode>();
  store_.submit([user,target](FamilyStore &v){
    v.recall(user,false,target.get(),true);
    if (!target->id.empty() && (target->status=="completed" || !target->photo_uid.empty() ||
        v.episodes({},false,false,"title:"+target->title).size()!=1)) *target={};
    return std::string{};
  },[this,target,epoch=photo_epoch_](const auto &error){
    if (error.empty() && epoch==photo_epoch_ && enabled_ && part_id_.empty())
      select_photo_target(target->id,target->revision);
  },true);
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
  if (store_.asynchronous()) {
    struct Draft {
      Episode episode;
      std::string id, evidence;
      unsigned photo_revision = 0;
      std::set<std::string> seen;
    };
    auto output = std::make_shared<Draft>();
    store_.submit([spoken,partial,output,question=question_,part=part_id_,
        last=last_id_,names=private_names_,seen=seen_,requests=requests_,
        linking=links_ && photo_turn_](FamilyStore &v){
      MemoryManager m(v);
      m.links_=m.photo_turn_=linking;
      m.turn_revision_=v.revision();
      m.question_=question;
      m.private_names_=names;
      m.part_id_=part;
      m.last_id_=last;
      m.requests_=requests;
      m.seen_=seen;
      m.checkpoint(spoken,partial);
      if (auto t=m.photo_target()) output->photo_revision=t->revision;
      output->episode=std::move(m.draft_);
      output->evidence=std::move(m.evidence_);
      output->id=std::move(m.part_id_);
      output->seen=std::move(m.seen_);
      return std::string{};
    }, [this,output,turn=turn_number_,epoch=photo_epoch_](auto &error){
      if (!error.empty() || output->id.empty() || !enabled_ ||
          turn!=turn_number_ || !store_.can_learn()) return;
      if (photo_epoch_==epoch)
        select_photo_target(output->id,output->photo_revision);
      part_id_=last_id_=output->id;
      seen_=std::move(output->seen);
      turn_revision_=store_.revision();
      abandon();
      if (!output->evidence.empty()) {
        draft_=std::move(output->episode);
        evidence_=std::move(output->evidence);
        generation_=store_.revision();
      }
    },true);
    return;
  }
  TurnPolicy q(question_), answer(spoken);
  for (const auto &private_name : private_names_)
    if (mentioned(q.user, private_name) || mentioned(answer.user, private_name))
      return;
  // Decide whether there is evidence worth keeping. The user can invent
  // an entirely new activity without registering a type, tool or trigger.
  if (q.weather() ||
      q.has({"哪些",     "到哪",   "以前写过", "读一遍", "上回的结论",
             "进度",     "怎么写", "如何写",   "别存",   "不要存",
             "不想",     "不要再", "取消",     "撤销",   "关闭",
             "不需要",   "别做",   "不要做",   "不用了", "先别",
             "还没决定", "do not", "don't",    "cancel"}) ||
      answer.has({"任务失败", "未能完成", "无法完成", "取消了", "请先选择",
                  "未能保存", "不知道上次", "还没有记录", "请告诉我",
                  "要不要继续", "don't remember", "no verified", "要不要接着",
                  "你想听", "which one"}))
    return;
  const bool resume = resume_request(q) && !fresh_task(q);
  if (!resume && q.has({"上次", "之前", "昨天", "last time", "yesterday",
                        "重新读", "再讲一遍", "再听", "again"}))
    return;
  auto events = clauses(spoken);
  if (events.empty())
    return;
  const bool named = !quoted_title(spoken).empty();
  const bool has_step =
      answer.has({"下一",       "下次",     "我们决定",  "我们的想法",
                  "一起想的",   "我答应",   "已经",      "还没",
                  "尚未",       "接下来",   "决定了",    "约好了",
                  "待确认",     "第一步",   "最后一步",  "完成了",
                  "结束了",     "讲完了",   "next step", "next time",
                  "we decided", "our idea", "i promise", "to be continued",
                  "the end"});
  const bool shared = q.has({"一起", "我们来", "咱们", "教我", "陪我", "帮我做",
                             "let's ", "together", "teach me "});
  const bool conversation =
      q.has({"聊聊", "谈谈", "tell me about ", "let's discuss "});
  const bool label_only = conversation && !has_step && !named;
  if (!resume && part_id_.empty() && !named && !has_step && !conversation &&
      !(shared && events.size() >= 2) &&
      !(spoken.size() >= 300 && events.size() >= 3))
    return;
  if (!resume && !shared && !named &&
      q.has({"什么是", "是什么意思", "为什么", "谁写的", "怎么回事",
             "有什么区别", "什么叫", "what is ", "what are ", "why ",
             "who wrote "}))
    return;

  Episode e;
  if (!part_id_.empty()) {
    for (auto &item : store_.episodes({}, false, false, part_id_))
      if (item.id == part_id_)
        e = item;
  } else if (resume) {
    // Use exactly the same selected record that grounded the reply.
    store_.recall(question_, false, &e);
  }
  if ((!part_id_.empty() || resume) &&
      (e.id.empty() || e.status == "completed"))
    return;
  auto title = local_title(spoken, events);
  // A short phrase can disambiguate otherwise identical titles. Never copy
  // a whole utterance, private facts, or a long request into a goal.
  std::string goal = q.user;
  for (std::string prefix :
       {"请",         "我们",    "咱们",     "帮我",    "给我",
        "陪我",       "一起",    "来",       "讲一个",  "讲个",
        "玩个",       "做个",    "做",       "制定",    "开始一个",
        "聊聊",       "谈谈",    "let's ",   "please ", "tell me about ",
        "tell me a ", "make a ", "write a ", "new ",    "新"})
    if (!goal.rfind(prefix, 0))
      goal.erase(0, prefix.size());
  if (goal == q.user || goal.empty() || goal.size() > 72 ||
      TurnPolicy(goal).has({"我",   "你",   "他",   "她",  "朋友", "同学",
                            "喜欢", "今年", "叫做", "岁",  "my ",  "your ",
                            "our ", "his ", "her ", "me ", "us ",  "i ",
                            "we ",  "？",   "?",    "。",  "，",   "、",
                            "；",   "\n"}))
    goal.clear();
  if (label_only) {
    if (goal.empty() || goal.size() > 48)
      return;
    title = goal;
  }
  if (title.empty() || title == spoken)
    return;
  bool linkable=links_ && photo_turn_ && e.photo_uid.empty() && !q.negative();
  if (linkable && resume && part_id_.empty()) {
    Episode unique;
    store_.recall(question_,false,&unique,true);
    linkable=!unique.id.empty() && unique.id==e.id;
  }
  if (e.id.empty() && !fresh_task(q)) {
    for (auto &item : store_.episodes({}, false, false, "title:" + title)) {
      if (!item.photo_uid.empty())
        continue;
      if (item.title != title ||
          (item.goal != goal && !(item.id == last_id_ && goal.empty())))
        continue;
      if (!e.id.empty())
        return;
      // Title-based consolidation alone is not consent to attach a photo.
      linkable=false;
      e = item;
    }
  }
  if (e.id.empty()) {
    e.title = title;
    e.goal = goal;
  } else if (!seen_.count(e.id))
    ++e.sessions;
  if (!label_only) {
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
  if (e.tags.empty())
    e.tags.push_back(clip_utf8(e.title, 48));
  const bool finished = answer.has(
      {"已经完成", "完成了", "结束了", "做完了", "讲完了", "已解决", "最终结论",
       "全剧终", "大结局", "we finished", "completed", "the end", "game over"});
  const bool pending =
      answer.has({"尚未", "还没", "没完成", "下一", "下次", "接下来", "待确认",
                  "next ", "to be continued"});
  if (!partial && (label_only || (finished && !pending)))
    e.status = "completed";
  else if (e.progress.empty() && e.summary.empty())
    e.status = "unknown";
  else
    e.status = "unfinished";
  // Keep the last confirmed outcome separate so it is never lost when
  // tightening the synopsis. Do not record a final answer twice.
  if (e.status == "completed")
    e.summary = clip_utf8(e.summary, 120);
  if (linkable) {
    auto named=store_.episodes({},false,false,"title:"+e.title);
    linkable=e.id.empty() ? named.empty() : named.size()==1 && named.front().id==e.id;
  }
  if (store_.unavailable() || !store_.put_episode(e))
    return;
  if (linkable) select_photo_target(e.id,e.revision);
  turn_revision_ = store_.revision();
  part_id_ = last_id_ = e.id;
  store_.focus(e.id);
  seen_.insert(e.id);
  abandon();
  if (requests_ < 2 && !label_only) {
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
        // Preserve a verified short name alongside the
        // full name. Restrict stripping to repeated Chinese nicknames.
        const std::string name = v->valuestring;
        if (std::string(k) == "characters" && name.size() >= 12 &&
            name.rfind("小", 0) == 0 &&
            (uint8_t(name[name.size() - 6]) & 0xf0) == 0xe0 &&
            name.substr(name.size() - 6, 3) == name.substr(name.size() - 3)) {
          auto short_name = name.substr(0, name.size() - 6);
          if (dest.size() < 5 &&
              std::find(dest.begin(), dest.end(), short_name) == dest.end())
            dest.push_back(short_name);
        }
        if (dest.size() < 6 &&
            std::find(dest.begin(), dest.end(), v->valuestring) == dest.end())
          dest.emplace_back(v->valuestring);
      }
    }
  }
  if (ok && store_.asynchronous()) {
    store_.submit([update](FamilyStore &v) mutable {
      return v.put_episode(update) ? std::string{} : std::string("stale");
    },[this,turn=turn_number_](auto &err){
      if (!err.empty()) ++store_.summary_errors;
      else if (turn==turn_number_) turn_revision_=store_.revision();
    },true);
    abandon();
    return;
  }
  if (!ok || !store_.put_episode(update))
    ++store_.summary_errors;
  else
    turn_revision_ = store_.revision();
  abandon();
}
