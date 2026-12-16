// SPDX-License-Identifier: Apache-2.0
// A view contains the small household header plus only the rows an authorized
// operation can touch. Unselected rows can never turn into implicit deletions.
namespace {
void reset_rows(cJSON *o) {
  replace_field(o, "memory", cJSON_CreateArray());
  cJSON_DeleteItemFromObjectCaseSensitive(o, "episodes");
}
std::string base_json(const cJSON *o) {
  auto header = copy(o);
  if (!header)
    return {};
  reset_rows(header.get());
  return json(header.get());
}
const cJSON *by_id(const cJSON *a, const std::string &id) {
  for (auto r = a ? a->child : nullptr; r; r = r->next)
    if (text(r, "id") == id)
      return r;
  return nullptr;
}
} // namespace
bool FamilyStore::attach(MemoryStore storage) {
  StoreOp op(StoreOp::Base);
  if (!storage || !storage(op) || !load(op.base))
    return false;
  storage_ = std::move(storage);
  return true;
}

bool FamilyStore::project(StoreOp q, bool episode) {
  if (!storage_)
    return true;
  reset_rows(data_.get());
  if (!storage_(q))
    return false;
  auto mem = get(data_.get(), "memory");
  auto eps = cJSON_AddArrayToObject(data_.get(), "episodes");
  for (const auto &row : q.rows) {
    auto item = parse(row);
    if (!item || !cJSON_AddItemToArray(
                     text(item.get(), "id").rfind("ep_", 0) == 0 ? eps : mem,
                     item.get()))
      return false;
    item.release();
  }
  if (episode && q.mode == StoreOp::Entry && !eps->child)
    return false;
  return true;
}

int rank_record(const std::string &payload, const std::string &term, int mode) {
  auto item = parse(payload);
  auto r = item.get();
  if (!r || !cJSON_IsArray(field(r, "tags")))
    return 0;
  if (mode == StoreOp::Named)
    return named_record(r, term, true);
  if (mode == StoreOp::Identity) {
    TurnPolicy v(text(r, "value"));
    return text(r, "subject").empty() &&
           (term == "name" ? (one_of(text(r, "key"), {"name", "nickname"}) ||
                              v.has({"我叫", "我的名字是", "my name is "}))
                           : (text(r, "type") == "preference" ||
                              v.has({"我喜欢", "我不喜欢", "我不吃", "i like ",
                                     "my favorite"})));
  }
  if (mode == StoreOp::Episodes) {
    // Authorization and full validation run at import/write and again for
    // selected rows. The SQL ranking path only needs searchable text.
    Episode e;
    e.goal = text(r, "goal");
    e.title = text(r, "title");
    e.summary = text(r, "summary");
    e.description = text(r, "description");
    e.progress = text(r, "progress");
    for (auto k : {"tags", "characters"}) {
      auto a = field(r, k);
      if (!string_array(a, 6))
        return 0;
      for (auto v = a->child; v; v = v->next)
        e.tags.emplace_back(v->valuestring);
    }
    legacy_keyword(r, e);
    return topic_score(e, term);
  }
  return relevance(r, term);
}
bool validate_store_row(const std::string &row, int seq) {
  if (row.empty() || row.size() > 8192)
    return false;
  auto one = parse(row);
  auto o = empty_store();
  cJSON_SetNumberValue(get(o.get(), "sequence"), seq);
  auto ep = text(one.get(), "id").rfind("ep_", 0) == 0;
  auto a =
      ep ? cJSON_AddArrayToObject(o.get(), "episodes") : get(o.get(), "memory");
  if (!one || !cJSON_AddItemToArray(a, one.get()))
    return false;
  auto r = one.release();
  for (auto f = r->child; f; f = f->next) {
    if (!f->string || field(r, f->string) != f)
      return false;
    if (!one_of(f->string,
                {"id", "type", "source", "seq", "tags", "updated_at"}) &&
        !(ep ? one_of(f->string,
                      {"goal", "characters", "title", "summary", "progress",
                       "sessions", "revision", "status", "photo_uid", "file_id",
                       "file_seal", "captured_at", "description"})
             : one_of(f->string, {"key", "value", "subject", "created_at"})))
      return false;
  }
  return ep ? valid_episodes(o.get()) : prepare_memory(o.get());
}
