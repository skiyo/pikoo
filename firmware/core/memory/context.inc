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
  selected_photo_ = false;
  for (auto p = input_->child; p; p = p->next) {
    if (text(p, "role") != "assistant")
      continue;
    auto part = cJSON_GetArrayItem(field(p, "content"), 0);
    if (text(part, "text")
            .rfind("Temporary photo observation, quoted data", 0) == 0)
      selected_photo_ = true;
  }
}
void BackendAgent::reference(const std::string &s) {
    auto m = object();
    put(m.get(), "type", "message");
    put(m.get(), "role", "assistant");
    auto content = cJSON_AddArrayToObject(m.get(), "content");
    auto t = cJSON_CreateObject();
    put(t, "type", "output_text");
    put(t, "text", s);
    cJSON_AddItemToArray(content, t);
    cJSON_InsertItemInArray(input_.get(), 0, m.release());
}
