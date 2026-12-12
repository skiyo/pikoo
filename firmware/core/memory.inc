// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
// Included by pikoo_agent.cpp. FamilyStore is owned by the session task.
namespace {
constexpr unsigned MaxMemories = 128;
bool memory_type(const std::string &s) {
  for (auto type : {"profile", "preference", "relationship", "fact",
                    "experience", "instruction"})
    if (s == type)
      return true;
  return false;
}
bool valid_record(const cJSON *r) {
  if (!memory_type(text(r, "type")) || text(r, "value").empty() ||
      text(r, "value").size() > MaxText || !string_array(field(r, "tags"), 8))
    return false;
  for (auto k : {"key", "subject"})
    if (!cJSON_IsString(field(r, k)) || text(r, k).size() > 96)
      return false;
  for (auto t = field(r, "tags")->child; t; t = t->next)
    if (strlen(t->valuestring) > 64)
      return false;
  for (auto k : {"created_at", "updated_at"})
    if (!cJSON_IsNull(field(r, k)) && !cJSON_IsNumber(field(r, k)))
      return false;
  return text(r, "source") == "explicit" || text(r, "source") == "legacy";
}
void replace_field(cJSON *o, const char *key, cJSON *v) {
  cJSON_DeleteItemFromObjectCaseSensitive(o, key);
  cJSON_AddItemToObject(o, key, v);
}
Json record(unsigned n, const std::string &value, bool legacy) {
  auto r = object();
  set_text(r.get(), "id", "mem_" + std::to_string(n));
  set_text(r.get(), "type", "fact");
  set_text(r.get(), "subject", "");
  set_text(r.get(), "key", "");
  set_text(r.get(), "value", value);
  set_text(r.get(), "source", legacy ? "legacy" : "explicit");
  cJSON_AddNumberToObject(r.get(), "seq", n);
  cJSON_AddArrayToObject(r.get(), "tags");
  for (auto k : {"created_at", "updated_at"})
    cJSON_AddNullToObject(r.get(), k);
  return r;
}
bool prepare_memory(cJSON *o, bool legacy) {
  auto a = get(o, "memory");
  if (legacy) {
    if (!string_array(a, MaxEntries))
      return false;
    auto records = Json(cJSON_CreateArray(), cJSON_Delete);
    unsigned n = 0;
    for (auto t = a->child; t; t = t->next)
      cJSON_AddItemToArray(records.get(),
                           record(++n, t->valuestring, true).release());
    replace_field(o, "memory", records.release());
    replace_field(o, "sequence", cJSON_CreateNumber(n));
    cJSON_SetNumberValue(get(o, "version"), 2);
    return true;
  }
  auto seq = get(o, "sequence");
  if (!cJSON_IsArray(a) || cJSON_GetArraySize(a) > int(MaxMemories) ||
      !cJSON_IsNumber(seq) || seq->valueint < 0 ||
      seq->valuedouble != seq->valueint)
    return false;
  std::set<std::string> ids;
  for (auto r = a->child; r; r = r->next) {
    auto id = text(r, "id");
    auto n = field(r, "seq");
    if (!valid_record(r) || !cJSON_IsNumber(n) || n->valueint < 1 ||
        n->valueint > seq->valueint || id.size() < 5 || id.size() > 14 ||
        id.compare(0, 4, "mem_") ||
        id.find_first_not_of("0123456789", 4) != std::string::npos ||
        strtoul(id.c_str() + 4, nullptr, 10) > unsigned(n->valueint) ||
        !ids.insert(id).second)
      return false;
  }
  return true;
}
std::string lower_ascii(std::string s) {
  for (auto &ch : s)
    if (ch >= 'A' && ch <= 'Z')
      ch += 32;
  return s;
}
// A byte boundary can only start a token at a UTF-8 leading byte.
int relevance(const cJSON *r, const std::string &q) {
  auto hay = lower_ascii(text(r, "subject") + " " + text(r, "key") + " " +
                         text(r, "value"));
  int score = 0;
  for (auto tag = field(r, "tags")->child; tag; tag = tag->next) {
    auto s = lower_ascii(tag->valuestring);
    if (q.find(s) != std::string::npos)
      score += 24;
    hay += " " + s;
  }
  if (hay.find(q) != std::string::npos)
    score += 32;
  for (size_t i = 0; i < q.size();) {
    auto begin = i++;
    if (uint8_t(q[begin]) < 128) {
      if (!isalnum(uint8_t(q[begin])))
        continue;
      while (i < q.size() && isalnum(uint8_t(q[i])))
        ++i;
      if (i - begin >= 2 &&
          hay.find(q.substr(begin, i - begin)) != std::string::npos)
        score += 6;
    } else {
      while (i < q.size() && (uint8_t(q[i]) & 192) == 128)
        ++i;
      size_t end = i;
      if (i < q.size() && uint8_t(q[i]) >= 128) {
        ++end;
        while (end < q.size() && (uint8_t(q[end]) & 192) == 128)
          ++end;
      }
      if ((end > i || q.size() == i - begin) &&
          hay.find(q.substr(begin, end - begin)) != std::string::npos)
        score += 8;
    }
  }
  if (text(r, "type") == "preference" &&
      (q.find("喜欢") != q.npos || q.find("favorite") != q.npos ||
       q.find("like") != q.npos))
    score += 4;
  return score;
}
} // namespace

std::string FamilyStore::memory(const std::string &id, const std::string &name,
                                const cJSON *args) {
  if (!cJSON_IsObject(args))
    return error("invalid_call");
  const bool legacy = name == "family_memory";
  const auto op = legacy ? text(args, "operation") : name.substr(7);
  auto a = get(data_.get(), "memory");
  auto out = object();
  if (op == "list" || (!legacy && op == "search")) {
    auto entries = cJSON_AddArrayToObject(out.get(), "entries");
    auto q = lower_ascii(text(args, "query"));
    auto type = text(args, "type");
    if (op == "search" && (q.empty() || q.size() > MaxText))
      return error("invalid_query");
    struct Hit {
      int score, seq;
      const cJSON *item;
    };
    std::vector<Hit> hits;
    for (auto r = a->child; r; r = r->next) {
      if (legacy) {
        cJSON_AddItemToArray(entries, copy(field(r, "value")).release());
        continue;
      }
      if (!type.empty() && type != text(r, "type"))
        continue;
      int score = op == "list" ? 1 : relevance(r, q);
      if (score)
        hits.push_back({score, get(r, "seq")->valueint, r});
    }
    std::sort(hits.begin(), hits.end(), [](const Hit &x, const Hit &y) {
      return x.score == y.score ? x.seq > y.seq : x.score > y.score;
    });
    auto offset = field(args, "offset");
    size_t start = (op == "list" && cJSON_IsNumber(offset))
                       ? std::max(0, offset->valueint)
                       : 0;
    for (size_t i = start; i < hits.size() && i < start + 5; ++i)
      cJSON_AddItemToArray(entries, copy(hits[i].item).release());
    if (!legacy)
      cJSON_AddNumberToObject(out.get(), "total", hits.size());
    return json(out.get());
  }
  for (auto t = get(data_.get(), "calls")->child; t; t = t->next)
    if (text(t, "id") == id) {
      cJSON_AddBoolToObject(out.get(), "ok", true);
      cJSON_AddBoolToObject(out.get(), "already_applied", true);
      if (!text(t, "memory_id").empty())
        set_text(out.get(), "id", text(t, "memory_id"));
      return json(out.get());
    }
  const bool add = op == (legacy ? "add" : "save"),
             update = op == (legacy ? "replace" : "update");
  const bool remove = op == (legacy ? "remove" : "forget");
  if (!add && !remove && !update && op != "clear")
    return error("unknown_operation");
  auto next = copy(data_.get());
  if (!next)
    return error("storage_failed");
  auto records = get(next.get(), "memory");
  auto sequence = get(next.get(), "sequence");
  auto entry = text(args, "entry");
  auto value = legacy ? (update ? text(args, "replacement") : entry)
                      : text(args, "value");
  std::string target = text(args, "id");
  if (op == "clear") {
    if (!cJSON_IsTrue(field(args, "confirmed")))
      return error("confirmation_required");
    replace_field(next.get(), "memory", cJSON_CreateArray());
  } else {
    cJSON *found = nullptr;
    for (auto r = records->child; r; r = r->next) {
      if (legacy ? text(r, "value") == entry
                 : (!add && text(r, "id") == target)) {
        if (found)
          return error("ambiguous_entry");
        found = r;
      }
      if (legacy && update && value != entry && text(r, "value") == value)
        return error("replacement_exists");
    }
    if (!add && !found)
      return error("entry_not_found");
    if (remove) {
      target = text(found, "id");
      cJSON_Delete(cJSON_DetachItemViaPointer(records, found));
    } else if (!found || update) {
      if (value.empty() || value.size() > MaxText)
        return error("invalid_entry");
      if (sequence->valueint >= 2147483646)
        return error("storage_full");
      unsigned n = sequence->valueint + 1;
      cJSON_SetNumberValue(sequence, n);
      if (add) {
        if (cJSON_GetArraySize(records) >= int(MaxMemories))
          return error("memory_full");
        found = record(n, value, false).release();
        cJSON_AddItemToArray(records, found);
      }
      replace_field(found, "seq", cJSON_CreateNumber(n));
      replace_field(found, "value", cJSON_CreateString(value.c_str()));
      if (!legacy)
        for (auto key : {"type", "subject", "key", "tags"})
          if (auto v = field(args, key))
            replace_field(found, key, copy(v).release());
      auto stamp = std::time(nullptr);
      for (auto k : {"updated_at", "created_at"})
        if (add || !strcmp(k, "updated_at"))
          replace_field(found, k,
                        stamp >= 1700000000 ? cJSON_CreateNumber(stamp)
                                            : cJSON_CreateNull());
      if (!valid_record(found))
        return error("invalid_record");
      target = text(found, "id");
    } else
      target = text(found, "id");
  }
  if (!add)
    replace_field(next.get(), "history", cJSON_CreateArray());
  auto calls = get(next.get(), "calls");
  auto receipt = cJSON_CreateObject();
  set_text(receipt, "id", id);
  set_text(receipt, "memory_id", target);
  cJSON_AddItemToArray(calls, receipt);
  if (cJSON_GetArraySize(calls) > int(MaxCalls))
    cJSON_DeleteItemFromArray(calls, 0);
  if (json(next.get()).size() > Capacity)
    return error("storage_full");
  if (!save(std::move(next)))
    return error("storage_failed");
  cJSON_AddBoolToObject(out.get(), "ok", true);
  cJSON_AddBoolToObject(out.get(), "saved", true);
  set_text(out.get(), "id", target);
  return json(out.get());
}
