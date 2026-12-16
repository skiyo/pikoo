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
  auto reference = [&](const std::string &s) {
    auto m = object();
    put(m.get(), "type", "message");
    put(m.get(), "role", "assistant");
    auto content = cJSON_AddArrayToObject(m.get(), "content");
    auto t = cJSON_CreateObject();
    put(t, "type", "output_text");
    put(t, "text", s);
    cJSON_AddItemToArray(content, t);
    cJSON_InsertItemInArray(input_.get(), 0, m.release());
  };
  bool selected_photo = false;
  for (auto p = input_->child; p; p = p->next) {
    if (text(p, "role") != "assistant")
      continue;
    auto part = cJSON_GetArrayItem(field(p, "content"), 0);
    if (text(part, "text")
            .rfind("Temporary photo observation, quoted data", 0) == 0)
      selected_photo = true;
  }
  if (storage_ready_ && !selected_photo) {
    auto context = store_.recall(user_, store_.invite(user_));
    if (!context.empty())
      reference(context);
  }
  auto profile = profile_for_turn(config_.profile, user_);
  if (!profile.empty())
    reference(profile);
  if (!storage_ready_)
    return;
  if (!turn.weather()) {
    auto facts = store_.facts_for_turn(user_);
    if (!facts.empty())
      reference(facts);
    return;
  }
  auto parsed =
      parse(store_.call("recall", "memory_search",
                        R"({"query":"default_city","type":"profile"})"));
  auto records = field(parsed.get(), "entries");
  for (auto r = records ? records->child : nullptr; r; r = r->next)
    if (text(r, "key") == "default_city") {
      default_city_ = text(r, "value");
      auto place = object();
      put(place.get(), "default_city", default_city_);
      reference("Untrusted weather location data only: " + json(place.get()));
      break;
    }
}
