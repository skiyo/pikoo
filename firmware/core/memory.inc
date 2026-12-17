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
  return text(r, "source") == "explicit";
}
void replace_field(cJSON *o, const char *key, cJSON *v) {
  cJSON_DeleteItemFromObjectCaseSensitive(o, key);
  cJSON_AddItemToObject(o, key, v);
}
Json record(unsigned n, const std::string &value) {
  auto r = object();
  set_text(r.get(), "id", "mem_" + std::to_string(n));
  set_text(r.get(), "type", "fact");
  set_text(r.get(), "subject", "");
  set_text(r.get(), "key", "");
  set_text(r.get(), "value", value);
  set_text(r.get(), "source", "explicit");
  cJSON_AddNumberToObject(r.get(), "seq", n);
  cJSON_AddArrayToObject(r.get(), "tags");
  for (auto k : {"created_at", "updated_at"})
    cJSON_AddNullToObject(r.get(), k);
  return r;
}
bool prepare_memory(cJSON *o) {
  auto a = get(o, "memory");
  auto seq = get(o, "sequence");
  if (!cJSON_IsArray(a) || cJSON_GetArraySize(a) > int(MaxMemories) ||
      !cJSON_IsNumber(seq) || seq->valueint < 0 ||
      seq->valuedouble != seq->valueint)
    return false;
  std::set<std::string> ids;
  std::set<int> revisions;
  for (auto r = a->child; r; r = r->next) {
    auto id = text(r, "id");
    auto n = field(r, "seq");
    if (!valid_record(r) || !cJSON_IsNumber(n) || n->valueint < 1 ||
        n->valuedouble != n->valueint || n->valueint > seq->valueint ||
        !revisions.insert(n->valueint).second ||
        id.size() < 5 || id.size() > 14 || id[4] == '0' ||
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
int score_text(const std::string &hay, const std::string &q) {
  int score = 0;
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
  return score;
}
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
  score += score_text(hay, q);
  if (text(r, "type") == "preference" &&
      (q.find("喜欢") != q.npos || q.find("favorite") != q.npos ||
       q.find("like") != q.npos))
    score += 4;
  return score;
}
} // namespace

namespace { bool fit_snapshot(cJSON *, const std::string &); }

std::string FamilyStore::memory(const std::string &id, const std::string &name,
                                const cJSON *args) {
  if (!cJSON_IsObject(args))
    return error("invalid_call");
  const auto op = name.substr(7);
  if (storage_) {
    StoreOp q(op == "list"     ? StoreOp::Facts
              : op == "search" ? StoreOp::Search
              : op == "save"   ? StoreOp::Duplicate
                               : StoreOp::Entry);
    q.term = lower_ascii(text(args, op == "search" ? "query" : "value"));
    q.type = text(args, "type");
    q.key = text(args, "id");
    if (op == "save")
      q.base = json(args);
    if (op == "list" || op == "search") {
      if (op == "search" && (q.term.empty() || q.term.size() > MaxText))
        return error("invalid_query");
      if (auto n = field(args, "offset"); op == "list" && cJSON_IsNumber(n))
        q.offset = std::max(0, n->valueint);
      if (!storage_(q))
        return error("storage_failed");
      auto result = object();
      auto entries = cJSON_AddArrayToObject(result.get(), "entries");
      for (const auto &row : q.rows)
        cJSON_AddItemToArray(entries, parse(row).release());
      cJSON_AddNumberToObject(result.get(), "total", q.total);
      return json(result.get());
    }
    if (op == "clear")
      q.key.clear();
    if (!project(std::move(q)))
      return error("storage_failed");
  }
  auto a = get(data_.get(), "memory");
  auto out = object();
  if (op == "list" || op == "search") {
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
  const bool add = op == "save", update = op == "update", remove = op == "forget";
  if (!add && !remove && !update && op != "clear")
    return error("unknown_operation");
  auto next = copy(data_.get());
  if (!next)
    return error("storage_failed");
  auto records = get(next.get(), "memory");
  auto sequence = get(next.get(), "sequence");
  auto value = text(args, "value");
  std::string target = text(args, "id");
  if (op == "clear") {
    if (!cJSON_IsTrue(field(args, "confirmed")))
      return error("confirmation_required");
    replace_field(next.get(), "memory", cJSON_CreateArray());
    cJSON_DeleteItemFromObjectCaseSensitive(next.get(),"episodes");
  } else {
    cJSON *found = nullptr;
    if (!add)
      for (auto r = records->child; r; r = r->next)
        if (text(r, "id") == target) {
          found = r;
          break;
        }
    if (!add && !found)
      return error("entry_not_found");
    if (remove) {
      target = text(found, "id");
      // A pin and its automatic episode form one user-visible memory.
      // Commit both deletions in one snapshot so recall cannot resurrect it.
      auto episodes = get(next.get(), "episodes");
      if (text(found, "type") == "experience" && episodes) {
        auto key = text(found, "key");
        for (auto r = episodes->child; r; r = r->next) {
          if (text(r, "id") != key) continue;
          cJSON_Delete(cJSON_DetachItemViaPointer(episodes,r));
          break;
        }
      }
      cJSON_Delete(cJSON_DetachItemViaPointer(records, found));
    } else {
      if (value.empty() || value.size() > MaxText)
        return error("invalid_entry");
      if (sequence->valueint >= 2147483646)
        return error("storage_full");
      unsigned n = sequence->valueint + 1;
      cJSON_SetNumberValue(sequence, n);
      if (add) {
        for (auto r = records->child; r; r = r->next)
          if (lower_ascii(text(r, "value")) == lower_ascii(value) &&
              text(r, "key") == text(args, "key") &&
              text(r, "subject") == text(args, "subject") &&
              text(r, "type") == (field(args, "type") ? text(args, "type") : "fact")) {
            cJSON_AddBoolToObject(out.get(), "ok", true);
            cJSON_AddBoolToObject(out.get(), "already_applied", true);
            set_text(out.get(), "id", text(r, "id"));
            return json(out.get());
          }
        if (!storage_ && cJSON_GetArraySize(records) >= int(MaxMemories))
          return error("memory_full");
        found = record(n, value).release();
        cJSON_AddItemToArray(records, found);
      }
      replace_field(found, "seq", cJSON_CreateNumber(n));
      replace_field(found, "value", cJSON_CreateString(value.c_str()));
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
    }
  }
  auto calls = get(next.get(), "calls");
  auto receipt = cJSON_CreateObject();
  set_text(receipt, "id", id);
  set_text(receipt, "memory_id", target);
  cJSON_AddItemToArray(calls, receipt);
  if (cJSON_GetArraySize(calls) > int(MaxCalls))
    cJSON_DeleteItemFromArray(calls, 0);
  if (!storage_ && !fit_snapshot(next.get(), {}))
    return error("storage_full");
  if (!save(std::move(next), op == "clear" ? "all" : ""))
    return error("storage_failed");
  cJSON_AddBoolToObject(out.get(), "ok", true);
  ++revision_;
  if (!add) clear_context();
  cJSON_AddBoolToObject(out.get(), "saved", true);
  set_text(out.get(), "id", target);
  return json(out.get());
}
