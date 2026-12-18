// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
bool BackendAgent::register_memory_tools() {
  bool ok = true;
  auto add = [this, &ok](const std::string &name, const char *desc,
                         const char *props, const char *required) {
    ok = ok && tools_.add(
        tool_definition(name, desc, props, required),
        [this, name](const std::string &id, const std::string &args, uint64_t at) {
          const auto token = token_;
          store_.submit([name,id,args,user=user_](FamilyStore &v){
            return name=="family_list" ? v.call(id,name,args)
                            : v.memory_for_turn(user,id,name,args);
          }, [this,at](auto &value){result(value,at);},false,
          [this,token]{return busy() && token==token_;}, id);
        },
        [this] { return storage_ready_; });
  };
  add("family_list", "Read or modify shopping and todo lists. Copy the full entry and replacement verbatim in the user language. Clarify ambiguous targets.",
      R"({"group":{"type":"string","enum":["shopping","todo"]},"operation":{"type":"string","enum":["list","add","remove","replace","clear"]},"entry":{"type":"string"},"replacement":{"type":"string"},"confirmed":{"type":"boolean"}})",
      R"(["group","operation"])");
  add("memory_search",
      "Find up to five matching household facts. Use short keywords.",
      R"({"query":{"type":"string"},"type":{"type":"string"}})",
      R"(["query"])");
  add("memory_list", "Browse records by type, five at a time.",
      R"({"type":{"type":"string"},"offset":{"type":"integer"}})", "[]");
  const char *fields =
      R"({"type":{"type":"string","enum":["profile","preference","relationship","fact","experience","instruction"]},"subject":{"type":"string"},"key":{"type":"string"},"value":{"type":"string"},"tags":{"type":"array","items":{"type":"string"}}})";
  add("memory_save",
      "Copy the complete requested fact verbatim as value, preserving negation and language. Never infer identity.", fields,
      R"(["type","value"])");
  std::string patch = std::string(R"({"id":{"type":"string"},)") + (fields + 1);
  add("memory_update", "Correct a known record by id. Retain unchanged fields.",
      patch.c_str(), R"(["id","value"])");
  add("memory_forget", "Delete one identified record.",
      R"({"id":{"type":"string"}})", R"(["id"])");
  add("memory_clear",
      "Require explicit confirmation to clear ALL household memories.",
      R"({"confirmed":{"type":"boolean"}})", R"(["confirmed"])");
  return ok;
}
