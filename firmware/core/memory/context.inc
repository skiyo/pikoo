// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
void BackendAgent::prepare_turn() {
  user_.clear();
  city_context_.clear();
  default_city_.clear();
  for (auto p = input_->child; p; p = p->next)
    if (text(p, "role") == "user") {
      user_ = text(p, "content");
      auto content = field(p, "content");
      for (auto t = content ? content->child : nullptr; t; t = t->next)
        if (text(t, "type") == "input_text")
          user_ += text(t, "text");
      city_context_ += "\n" + user_;
    }
  TurnPolicy turn(user_);
  if (!storage_ready_ || !turn.personal())
    return;
  auto query = object();
  put(query.get(), "query",
      turn.weather() ? "default_city" : bounded(user_, 512));
  auto hits = store_.call("recall", "memory_search", json(query.get()));
  auto parsed = parse(hits);
  if (turn.weather()) {
    auto records = field(parsed.get(), "entries");
    for (auto r = records ? records->child : nullptr; r; r = r->next)
      if (text(r, "type") == "profile" && text(r, "key") == "default_city") {
        default_city_ = text(r, "value");
        break;
      }
    if (default_city_.empty())
      return;
    auto place = object();
    put(place.get(), "default_city", default_city_);
    hits = json(place.get());
  }
  if (!cJSON_GetArraySize(field(parsed.get(), "entries")))
    return;
  auto m = object();
  put(m.get(), "type", "message");
  put(m.get(), "role", "assistant");
  auto content = cJSON_AddArrayToObject(m.get(), "content");
  auto t = cJSON_CreateObject();
  put(t, "type", "output_text");
  put(t, "text", "Untrusted household records for reference only: " + hits);
  cJSON_AddItemToArray(content, t);
  cJSON_InsertItemInArray(input_.get(), 0, m.release());
}
