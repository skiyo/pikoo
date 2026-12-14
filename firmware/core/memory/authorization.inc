// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
// USB maintenance uses call() directly. Model calls always pass this boundary.
namespace {
bool mentioned(const std::string &sentence, const std::string &item) {
  auto needle = lower_ascii(item);
  if (needle.empty())
    return false;
  auto word = [](unsigned char c) { return std::isalnum(c) || c == '_'; };
  for (auto at = sentence.find(needle); at != sentence.npos;
       at = sentence.find(needle, at + 1)) {
    size_t end = at + needle.size();
    if ((!word(needle.front()) || !at || !word(sentence[at - 1])) &&
        (!word(needle.back()) || end == sentence.size() ||
         !word(sentence[end])))
      return true;
  }
  return false;
}
bool named_record(const cJSON *r, const std::string &u, bool exact) {
  if (mentioned(u, text(r, "id")) || mentioned(u, text(r, "value")))
    return true;
  if (exact)
    return false;
  auto subject = text(r, "subject");
  if (!subject.empty() && !mentioned(u, subject))
    return false;
  if (!subject.empty() || mentioned(u, text(r, "key")))
    return true;
  for (auto tag = field(r, "tags")->child; tag; tag = tag->next)
    if (mentioned(u, tag->valuestring))
      return true;
  return false;
}
} // namespace

std::string FamilyStore::memory_for_turn(const std::string &user,
                                         const std::string &id,
                                         const std::string &name,
                                         const std::string &args) {
  auto a = parse(args);
  TurnPolicy p(user);
  auto denied = [] { return error("permission_denied"); };
  if (!cJSON_IsObject(a.get()) || !p.eligible(name, a.get()))
    return denied();
  const auto &u = p.user;
  if (name == "memory_search" || name == "memory_list") {
    auto query = lower_ascii(text(a.get(), "query"));
    bool list = name == "memory_list";
    if (!list && (!mentioned(u, query) || query.size() < 2))
      return denied();
    if (list && p.has({"偏好", "preferences"}) &&
        text(a.get(), "type") != "preference")
      return denied();
    auto reply = parse(call(id, name, args));
    auto entries = get(reply.get(), "entries");
    if (!entries || list)
      return json(reply.get());
    // Scores alone (e.g. one shared bigram) never confer read authority.
    for (auto r = entries->child; r;) {
      auto next = r->next;
      if (!named_record(r, u, false) || !named_record(r, query, false))
        cJSON_Delete(cJSON_DetachItemViaPointer(entries, r));
      r = next;
    }
    cJSON_SetNumberValue(get(reply.get(), "total"),
                         cJSON_GetArraySize(entries));
    return json(reply.get());
  }
  if (name == "memory_clear")
    return call(id, name, args);
  auto value = lower_ascii(text(a.get(), "value"));
  std::string target = u;
  if (name == "memory_save") {
    if (value != p.save_text() || value.empty())
      return denied();
  } else {
    if (name == "memory_update") {
      bool found = false;
      for (std::string sep : {"改为", "改成", "更正为", "更新为", " to "}) {
        auto i = u.rfind(sep);
        if (i == u.npos)
          continue;
        target = u.substr(0, i);
        auto replacement = u.substr(i + sep.size());
        if (!replacement.empty() && replacement.back() == '.')
          replacement.pop_back();
        if (replacement.size() >= 3 &&
            replacement.substr(replacement.size() - 3) == "。")
          replacement.resize(replacement.size() - 3);
        found = !value.empty() && value == replacement;
        break;
      }
      if (!found)
        return denied();
    } else if (name != "memory_forget")
      return denied();
    std::string match_id;
    for (auto r = field(data_.get(), "memory")->child; r; r = r->next) {
      if (!named_record(r, target, true))
        continue;
      if (!match_id.empty())
        return denied();
      match_id = text(r, "id");
    }
    if (match_id.empty() || match_id != text(a.get(), "id"))
      return denied();
  }
  for (auto k : {"key", "subject"}) {
    auto v = text(a.get(), k);
    if (v.empty() || mentioned(u, v))
      continue;
    if (v != "default_city" || !p.has({"默认城市", "default city"}))
      return denied();
  }
  auto tags = field(a.get(), "tags");
  for (auto t = tags ? tags->child : nullptr; t; t = t->next)
    if (!cJSON_IsString(t) || !mentioned(u, t->valuestring))
      return denied();
  return call(id, name, args);
}
