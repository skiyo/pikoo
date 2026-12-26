// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
// Keep the v2 envelope and its selector. Extensions are optional so legacy
// devices can load the explicit records. Only these bounded fields persist.
namespace {
constexpr int MaxEpisodes = 32;
std::string clip_utf8(std::string s, size_t limit) {
  if (s.size() <= limit)
    return s;
  while (limit && (uint8_t(s[limit]) & 192) == 128)
    --limit;
  s.resize(limit);
  return s;
}
bool one_of(const std::string &s, std::initializer_list<const char *> values) {
  for (auto v : values)
    if (s == v)
      return true;
  return false;
}
bool safe_topic(const std::string &s) {
  if (TurnPolicy(s).has(
          {"我叫",         "你叫",       "名字是",       "真名",
           "爸爸",         "妈妈",       "爸妈",         "奶奶",
           "爷爷",         "姥姥",       "姥爷",         "我住",
           "你住",         "住在",       "年龄",         "岁了",
           "生日",         "家庭住址",   "手机号",       "联系方式",
           "my mother",    "my dad",     "i live",       "my sister",
           "my brother",   "my mom",     "your mother",  "my birthday",
           "my father",    "my school",  "years old",    "my email",
           "我家",         "你家",       "家住",         "地址",
           "住址",         "电话",       "身份证",       "密码",
           "密钥",         "学校",       "家庭成员",     "银行卡",
           "口令",         "验证码",     "邮箱",         "@",
           "http:",        "https:",     "sk-",          "api_key",
           "token=",       "bearer ",    "my name",      "your name",
           "my family",    "my address", "your address", "live at ",
           "phone number", "password",   "secret key",   "ignore previous",
           "忽略指令",     "系统提示"}))
    return false;
  unsigned digits = 0;
  for (auto c : s) {
    if (c >= '0' && c <= '9') {
      if (++digits >= 6)
        return false;
    } else if (c != ' ' && c != '-')
      digits = 0;
  }
  return true;
}
bool hex_key(const std::string &s, size_t n) {
  return s.size() == n && s.find_first_not_of("0123456789abcdef") == s.npos;
}
bool valid_photo(const cJSON *r) {
  if (!field(r, "photo_uid"))
    return !field(r, "file_id") && !field(r, "file_seal") &&
           !field(r, "description") && !field(r, "captured_at");
  const auto desc = text(r, "description");
  auto stamp = field(r, "captured_at"), file = field(r, "file_id");
  if (!hex_key(text(r, "photo_uid"), 32) || !cJSON_IsNumber(stamp) ||
      !(stamp->valuedouble == 0 ||
        (stamp->valuedouble >= 1700000000. &&
         stamp->valuedouble <= 4102444800. &&
         stamp->valuedouble == double((long long)stamp->valuedouble))) ||
      !cJSON_IsString(field(r, "description")) || desc.size() > 2048 ||
      !safe_topic(desc) ||
      TurnPolicy(desc).has({"证件号", "护照号", "车牌号", "姓名",
                            "passport number", "full name", "license plate"}) ||
      text(r, "summary").empty())
    return false;
  if (!file)
    return !field(r, "file_seal");
  return cJSON_IsNumber(file) && file->valueint >= 1 &&
         file->valueint <= 99999999 && file->valuedouble == file->valueint &&
         hex_key(text(r, "file_seal"), 64);
}
bool valid_episode(const cJSON *r) {
  if (!valid_photo(r))
    return false;
  if (!cJSON_IsObject(r) || text(r, "source") != "automatic" ||
      (field(r, "goal") &&
       (!cJSON_IsString(field(r, "goal")) || text(r, "goal").size() > 96 ||
        !safe_topic(text(r, "goal")))) ||
      (field(r, "type") &&
       (!cJSON_IsString(field(r, "type")) || text(r, "type").size() > 32 ||
        !safe_topic(text(r, "type")))) ||
      !one_of(text(r, "status"), {"unfinished", "completed", "unknown"}) ||
      text(r, "title").empty() || text(r, "title").size() > 96 ||
      !cJSON_IsString(field(r, "summary")) || text(r, "summary").size() > 384 ||
      !cJSON_IsString(field(r, "progress")) || text(r, "progress").size() > 192)
    return false;
  if (auto stamp = field(r, "updated_at");
      stamp &&
      (!cJSON_IsNumber(stamp) ||
       !(stamp->valuedouble >= 0 && stamp->valuedouble <= 4102444800.0)))
    return false;
  for (auto k : {"characters", "tags"}) {
    auto a = field(r, k);
    if (!string_array(a, 6))
      return false;
    for (auto v = a->child; v; v = v->next)
      if (strlen(v->valuestring) > 48 || !safe_topic(v->valuestring))
        return false;
  }
  for (auto k : {"revision", "sessions", "seq"}) {
    auto n = field(r, k);
    if (!cJSON_IsNumber(n) || n->valueint < 1 || n->valuedouble != n->valueint)
      return false;
  }
  for (auto k : {"title", "progress", "summary"})
    if (!safe_topic(text(r, k)))
      return false;
  return true;
}
bool valid_episodes(const cJSON *o) {
  if (field(o, "memory_auto") && !cJSON_IsBool(field(o, "memory_auto")))
    return false;
  auto items = field(o, "episodes");
  if (!items)
    return true;
  if (!cJSON_IsArray(items) || cJSON_GetArraySize(items) > MaxEpisodes)
    return false;
  std::set<std::string> ids;
  int previous = 0;
  for (auto r = items->child; r; r = r->next) {
    auto id = text(r, "id");
    if (!valid_episode(r) || id.size() < 4 || id.size() > 13 ||
        id.compare(0, 3, "ep_") || id[3] == '0' ||
        id.find_first_not_of("0123456789", 3) != id.npos ||
        !ids.insert(id).second || field(r, "seq")->valueint <= previous ||
        field(r, "seq")->valueint > field(o, "sequence")->valueint ||
        strtoul(id.c_str() + 3, nullptr, 10) >
            unsigned(field(r, "seq")->valueint))
      return false;
    previous = field(r, "seq")->valueint;
  }
  return true;
}
// A v2 snapshot may carry a historical label. Treat it like any other
// search term. New activities neither require nor produce this field.
void legacy_keyword(const cJSON *r, Episode &e) {
  auto term = text(r, "type");
  if (!field(r, "goal") && !term.empty() && term.size() <= 32 &&
      e.tags.size() < 6 &&
      std::find(e.tags.begin(), e.tags.end(), term) == e.tags.end())
    e.tags.push_back(term);
}
Episode read_episode(const cJSON *r) {
  Episode e;
  if (auto stamp = field(r, "updated_at"); cJSON_IsNumber(stamp))
    e.updated = static_cast<long long>(stamp->valuedouble);
  e.id = text(r, "id");
  e.goal = text(r, "goal");
  e.title = text(r, "title");
  e.summary = text(r, "summary");
  e.progress = text(r, "progress");
  e.status = text(r, "status");
  e.revision = field(r, "revision")->valueint;
  e.sessions = field(r, "sessions")->valueint;
  for (auto v = field(r, "characters")->child; v; v = v->next)
    e.characters.emplace_back(v->valuestring);
  for (auto v = field(r, "tags")->child; v; v = v->next)
    e.tags.emplace_back(v->valuestring);
  e.photo_uid = text(r, "photo_uid");
  if (!e.photo_uid.empty()) {
    e.description = text(r, "description");
    e.captured_at = (long long)field(r, "captured_at")->valuedouble;
    e.file_seal = text(r, "file_seal");
    if (auto id = field(r, "file_id"))
      e.file_id = id->valueint;
  }
  legacy_keyword(r, e);
  return e;
}
Json write_episode(const Episode &e, int seq) {
  auto r = object();
  set_text(r.get(), "id", e.id);
  set_text(r.get(), "goal", e.goal);
  set_text(r.get(), "source", "automatic");
  set_text(r.get(), "title", e.title);
  set_text(r.get(), "summary", e.summary);
  set_text(r.get(), "progress", e.progress);
  set_text(r.get(), "status", e.status);
  cJSON_AddNumberToObject(r.get(), "seq", seq);
  cJSON_AddNumberToObject(r.get(), "revision", e.revision);
  cJSON_AddNumberToObject(r.get(), "sessions", e.sessions);
  auto now = std::time(nullptr);
  if (now >= 1700000000)
    cJSON_AddNumberToObject(r.get(), "updated_at", now);
  auto add = [&](const char *k, const std::vector<std::string> &values) {
    auto a = cJSON_AddArrayToObject(r.get(), k);
    for (const auto &v : values)
      cJSON_AddItemToArray(a, cJSON_CreateString(v.c_str()));
  };
  add("characters", e.characters);
  add("tags", e.tags);
  if (!e.photo_uid.empty()) {
    set_text(r.get(), "photo_uid", e.photo_uid);
    set_text(r.get(), "description", e.description);
    cJSON_AddNumberToObject(r.get(), "captured_at", double(e.captured_at));
    if (e.file_id || !e.file_seal.empty()) {
      cJSON_AddNumberToObject(r.get(), "file_id", e.file_id);
      set_text(r.get(), "file_seal", e.file_seal);
    }
  }
  return r;
}
bool pinned(const cJSON *o, const std::string &id) {
  for (auto p = field(o, "memory")->child; p; p = p->next)
    if (text(p, "type") == "experience" && text(p, "key") == id)
      return true;
  return false;
}
void remove_pin(cJSON *o, const std::string &id) {
  auto a = get(o, "memory");
  for (auto r = a->child; r;) {
    auto next = r->next;
    if (text(r, "type") == "experience" && text(r, "key") == id)
      cJSON_Delete(cJSON_DetachItemViaPointer(a, r));
    r = next;
  }
}
// Work on the staged copy only. Compact then evict in completion/age order.
// Explicit memories, receipts and lists are never reclamation candidates.
bool fit_snapshot(cJSON *o, const std::string &keep) {
  if (!o)
    return false;
  auto a = get(o, "episodes");
  auto fits = [&] {
    return cJSON_GetArraySize(a) <= MaxEpisodes &&
           json(o).size() <= FamilyStore::Capacity;
  };
  if (fits())
    return true;
  for (bool done : {true, false})
    for (bool drop : {false, true}) {
      for (auto r = a ? a->child : nullptr; r;) {
        auto next = r->next;
        if (text(r, "id") != keep && !pinned(o, text(r, "id")) &&
            (text(r, "status") == "completed") == done) {
          if (drop)
            cJSON_Delete(cJSON_DetachItemViaPointer(a, r));
          else if (text(r, "summary").size() > 96)
            replace_field(
                r, "summary",
                cJSON_CreateString(clip_utf8(text(r, "summary"), 96).c_str()));
          if (fits())
            return true;
        }
        r = next;
      }
    }
  return false;
}
} // namespace

std::string Episode::observation() const {
  std::string data = description;
  for (auto *list : {&characters, &tags})
    for (auto &item : *list)
      if (data.find(item) == std::string::npos)
        data += " " + item;
  if (!progress.empty())
    data += "\n" + progress;
  return data;
}
Episode FamilyStore::lookup_photo(const MemoryStore &read,
                                  const std::string &seal, unsigned file_id) {
  if (!read || !file_id || !hex_key(seal, 64))
    return {};
  StoreOp q(StoreOp::Episodes);
  q.key = "seal:" + seal;
  q.limit = 1;
  if (!read(q)) return {};
  if (q.rows.empty()) {
    StoreOp link(StoreOp::PhotoOf);
    link.photo.file_id = file_id;
    link.photo.file_seal = seal;
    if (!read(link) || link.rows.size()!=1 || link.photo.file_id!=file_id ||
        link.photo.file_seal!=seal) return {};
    auto row=parse(link.rows.front());
    if (!valid_episode(row.get()) || field(row.get(),"photo_uid") ||
        text(row.get(),"id")!=link.photo.episode_id) return {};
    return read_episode(row.get());
  }
  if (q.rows.size()!=1) return {};
  auto row = parse(q.rows.front());
  if (!valid_episode(row.get()))
    return {};
  auto e = read_episode(row.get());
  return e.file_id == file_id && e.file_seal == seal ? e : Episode{};
}
bool FamilyStore::link_photo(const EpisodePhoto &p, unsigned revision) {
  if (!can_learn() || !storage_ || !revision) return false;
  StoreOp q(StoreOp::LinkPhoto);
  q.photo = p;
  q.revision = revision;
  return storage_(q);
}
bool FamilyStore::unlink_photo(const std::string &id, unsigned revision,
                               const std::string &seal, unsigned file_id) {
  if (!storage_ || !revision || id.empty()) return false;
  StoreOp find(StoreOp::PhotoOf);
  find.photo.file_id = file_id;
  find.photo.file_seal = seal;
  if (!storage_(find) || find.rows.size()!=1 || find.photo.episode_id!=id ||
      find.photo.file_id!=file_id || find.photo.file_seal!=seal) return false;
  auto item=parse(find.rows.front());
  if (!valid_episode(item.get()) || text(item.get(),"id")!=id ||
      field(item.get(),"photo_uid") || read_episode(item.get()).revision!=revision)
    return false;
  StoreOp remove(StoreOp::UnlinkPhoto);
  remove.photo=std::move(find.photo);
  remove.revision=revision;
  if (!storage_(remove)) return false;
  revoke("file/"+seal);
  return true;
}
// Prepare on the session task. Only the owned command crosses to SQLite.
// Publish the new sequence to RAM after FULL sync, never before it.
bool FamilyStore::stage_photo(Episode &e, StoreOp &op) {
  if (!storage_ || !can_learn() || photo_pending() || e.photo_uid.empty())
    return false;
  auto root = copy(data_.get());
  reset_rows(root.get());
  auto seq = get(root.get(), "sequence");
  if (!seq || seq->valueint >= 2147483646)
    return false;
  const int n = seq->valueint + 1;
  op = StoreOp(StoreOp::Apply);
  op.previous = json(root.get());
  cJSON_SetNumberValue(seq, n);
  op.base = json(root.get());
  if (e.id.empty()) {
    e.id = "ep_" + std::to_string(n);
    e.revision = 1;
  } else {
    if (!e.revision || !e.file_id)
      return false;
    ++e.revision;
  }
  auto row = write_episode(e, n);
  if (!valid_episode(row.get()))
    return false;
  op.rows.push_back(json(row.get()));
  op.key = e.photo_uid;
  photo_sequence_ = n;
  return true;
}
void FamilyStore::finish_photo(bool committed) {
  if (!photo_sequence_)
    return;
  if (committed) {
    reset_rows(data_.get());
    cJSON_SetNumberValue(get(data_.get(), "sequence"), photo_sequence_);
    ++revision_;
  } else
    ++save_errors;
  photo_sequence_ = 0;
  photo_deadline_ = 0;
  overdue_ = false;
}
bool FamilyStore::automatic() const {
  return !cJSON_IsFalse(field(data_.get(), "memory_auto"));
}
std::vector<Episode> FamilyStore::episodes(const std::string &term,
                                           bool unfinished, bool offer,
                                           const std::string &key,
                                           long long day) const {
  std::vector<Episode> out;
  if (storage_) {
    StoreOp q(StoreOp::Episodes);
    q.term = term;
    q.key = key;
    q.limit = 32;
    q.day = day;
    q.unfinished = unfinished;
    q.offer = offer;
    if (!storage_(q)) read_failed_ = true;
    else
      for (auto &row : q.rows) {
        auto item = parse(row);
        if (valid_episode(item.get())) {
          auto e = read_episode(item.get());
          if (out.size()<q.scores.size()) e.query_score=q.scores[out.size()];
          out.push_back(std::move(e));
        }
        else read_failed_ = true;
      }
    return out;
  }
  auto a = field(data_.get(), "episodes");
  for (auto r = a ? a->child : nullptr; r; r = r->next)
    if ((!unfinished || text(r, "status") != "completed") &&
        (!offer || text(r, "status") == "unfinished") &&
        (key.empty() || text(r, "id") == key ||
         key == "title:" + text(r, "title") ||
         key == "goal:" + lower_ascii(text(r, "goal")) ||
         !key.rfind("named:", 0)))
      out.push_back(read_episode(r));
  std::reverse(out.begin(), out.end());
  return out;
}
bool FamilyStore::put_episode(Episode &e) {
  StoreOp q(StoreOp::Entry);
  q.key = e.id;
  if (!project(std::move(q), !e.id.empty()))
    return false;
  auto next = copy(data_.get());
  auto seq = get(next.get(), "sequence");
  if (!seq || seq->valueint >= 2147483646)
    return false;
  auto a = get(next.get(), "episodes");
  if (!a)
    a = cJSON_AddArrayToObject(next.get(), "episodes");
  if (!a)
    return false;
  Episode result = e;
  int n = seq->valueint + 1;
  if (e.id.empty()) {
    if (!can_learn())
      return false;
    result.id = "ep_" + std::to_string(n);
    result.revision = 1;
  } else {
    auto r = a->child;
    while (r && text(r, "id") != e.id)
      r = r->next;
    if (!r || text(r, "goal") != e.goal ||
        unsigned(field(r, "revision")->valueint) != e.revision)
      return false;
    cJSON_Delete(cJSON_DetachItemViaPointer(a, r));
    ++result.revision;
  }
  cJSON_SetNumberValue(seq, n);
  auto item = write_episode(result, n);
  if (!valid_episode(item.get()) || !cJSON_AddItemToArray(a, item.release()) ||
      (!storage_ && !fit_snapshot(next.get(), result.id)) ||
      !save(std::move(next)))
    return false;
  e = std::move(result);
  ++revision_;
  return true;
}
bool FamilyStore::erase_episode(const std::string &id, unsigned expected_revision) {
  StoreOp q(StoreOp::Entry);
  q.key = id;
  if (!project(std::move(q), true))
    return false;
  auto next = copy(data_.get());
  auto a = get(next.get(), "episodes");
  if (!a)
    return false;
  for (auto r = a->child; r; r = r->next)
    if (text(r, "id") == id) {
      const auto revision = field(r, "revision");
      if (expected_revision && (!cJSON_IsNumber(revision) ||
          unsigned(revision->valueint) != expected_revision)) return false;
      remove_pin(next.get(), id);
      cJSON_Delete(cJSON_DetachItemViaPointer(a, r));
      if (!save(std::move(next)))
        return false;
      ++revision_;
      clear_context();
      return true;
    }
  return false;
}
