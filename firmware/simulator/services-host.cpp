// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
// JSON-lines host driver for the actual C++ service adapters. No audio devices.
#include "pikoo_backend.hpp"
#include "pikoo_http.hpp"
#include "plugin_host.hpp"
#include "plugins/interaction/session_trace.hpp"
#include <iostream>
namespace {
std::vector<pikoo::HttpRequest> requests;
std::vector<std::string> replies, sent;
std::string saved;
pikoo::diagnostic::Trace history;
uint64_t event_time = 0;
pikoo::FamilyStore store([](const std::string &s) {
  saved = s;
  return true;
});
pikoo::BackendAgent *backend_ptr = nullptr;
pikoo::LiveAgent
    live(store, {[](const std::string &s) {
                   sent.push_back(s);
                   return true;
                 },
                 [](unsigned) { history.phase(event_time, "live_ready"); },
                 [](const std::string &) {},
                 [](int code) {
                   history.finish(event_time, code == 4003 ? "authentication" :
                                  code == 429 ? "rate_limit" : "live_protocol");
                 },
                 [](const char *) {}, [] {}, [] {}, [] {},
                 [](const std::string &id, const std::string &history,
                    uint64_t now) { backend_ptr->start(id, history, now); },
                 [] {
                   if (backend_ptr)
                     backend_ptr->cancel();
                 }});
pikoo::BackendAgent backend(
    store, [](pikoo::HttpRequest r) { requests.push_back(std::move(r)); },
    [](const std::string &id, const std::string &value) {
      replies.push_back(value);
      live.result(id, value);
    });
} // namespace
int main() {
  backend_ptr = &backend;
  pikoo::sim::PluginHost plugins(backend);
  std::string line;
  pikoo::HttpResponse http;
  while (std::getline(std::cin, line)) {
    auto q = pikoo::parse(line);
    if (!q) {
      std::cout << "{\"error\":\"invalid_json\"}" << std::endl;
      continue;
    }
    auto op = pikoo::text(q.get(), "op");
    auto now_field = pikoo::field(q.get(), "now");
    uint64_t now =
        cJSON_IsNumber(now_field) ? uint64_t(now_field->valuedouble) : 100;
    pikoo::sim::PluginHost::now = event_time = now;
    auto out = pikoo::object();
    requests.clear();
    replies.clear();
    sent.clear();
    // Diagnostics omit ordinary service fixtures, even when a pending
    // request or a private memory snapshot exists in this simulator.
    if (op == "session trace" || op == "status") {
      const auto last = history.latest();
      cJSON_AddBoolToObject(out.get(), "simulated", true);
      cJSON_AddNumberToObject(out.get(), "session_id", last.session);
      cJSON_AddStringToObject(out.get(), "wake_source", name(last.wake.source));
      cJSON_AddStringToObject(out.get(), "last_session_phase", last.phase);
      cJSON_AddStringToObject(out.get(), "last_disconnect_reason", last.reason);
      if (op == "session trace") {
        auto list = cJSON_AddArrayToObject(out.get(), "events");
        history.dump([&](const pikoo::diagnostic::Entry &e) {
          auto item = pikoo::object();
          cJSON_AddNumberToObject(item.get(), "session", e.session);
          cJSON_AddNumberToObject(item.get(), "ms", double(e.at));
          cJSON_AddStringToObject(item.get(), "event", e.event);
          cJSON_AddNumberToObject(item.get(), "value", e.value);
          cJSON_AddItemToArray(list, item.release());
        });
      }
      std::cout << pikoo::json(out.get()) << std::endl;
      continue;
    }
    if (op == "configure" || op == "validate") {
      pikoo::AgentConfig c;
      std::string error;
      bool ok = pikoo::decode_config(
          pikoo::json(pikoo::field(q.get(), "config")), c, error);
      cJSON_AddBoolToObject(out.get(), "valid", ok);
      cJSON_AddStringToObject(out.get(), "error", error.c_str());
      if (ok && op == "configure") {
        if (!plugins.configure(c, &live))
          return 2;
        live.configure(c);
      }
    } else if (op == "catalog") {
      cJSON_AddItemToObject(out.get(), "tools", backend.tools().schemas().release());
      cJSON_AddItemToObject(out.get(), "device",
          pikoo::parse(plugins.runtime.capabilities.snapshot()).release());
      cJSON_AddStringToObject(out.get(), "skills", plugins.runtime.capabilities.skills().c_str());
    } else if (op == "start")
      backend.start(pikoo::text(q.get(), "id"),
                    pikoo::json(pikoo::field(q.get(), "history")), now);
    else if (op == "complete") {
      auto token = pikoo::field(q.get(), "token"),
           status = pikoo::field(q.get(), "status");
      backend.complete({uint64_t(token ? token->valuedouble : 0),
                        status ? status->valueint : 0,
                        pikoo::text(q.get(), "body")},
                       now);
    } else if (op == "cancel")
      backend.cancel();
    else if (op == "tick") {
      plugins.tick(now);
      backend.tick(now);
      live.tick(now);
    } else if (op == "live_start") {
      backend.end_session();
      history.finish(now, "standby");
      history.begin({pikoo::diagnostic::Source::USB, 0, now});
      live.start(now, false, pikoo::LiveAgent::Rate, false,
                 cJSON_IsTrue(pikoo::field(q.get(), "reader")));
    } else if (op == "receive")
      live.receive(pikoo::json(pikoo::field(q.get(), "message")), now);
    else if (op=="memory_status" || op=="memory_console") {
      auto result=store.maintenance(op=="memory_status"?"status":pikoo::text(q.get(),"command"));
      cJSON_AddItemToObject(out.get(),"memory",pikoo::parse(result).release());
      std::cout << pikoo::json(out.get()) << std::endl;
      continue;
    } else if (op=="playback") {
      auto number=[&](const char *k) {
        auto n=pikoo::field(q.get(),k);
        return cJSON_IsNumber(n) && n->valueint>0 ? unsigned(n->valueint):0u;
      };
      if (number("samples")) live.memory.queued(number("epoch"),number("samples"),
          cJSON_IsTrue(pikoo::field(q.get(),"voiced")),now);
      live.memory.played(number("epoch"),number("pending"),now);
    } else if (op=="live_end") {
      backend.end_session();
      live.flush_context();
      live.reset();
      if (cJSON_IsTrue(pikoo::field(q.get(),"explicit"))) store.clear_context();
      else store.standby(now);
    } else if (op == "snapshot_load")
      cJSON_AddBoolToObject(out.get(), "loaded",
                            store.load(pikoo::text(q.get(), "snapshot")));
    else if (op == "http_begin")
      http = pikoo::HttpResponse{};
    else if (op == "http_feed") {
      auto bytes = pikoo::text(q.get(), "data");
      bool ok = http.feed(bytes.data(), bytes.size());
      if (cJSON_IsTrue(pikoo::field(q.get(), "eof")))
        ok = http.eof() && ok;
      cJSON_AddBoolToObject(out.get(), "ok", ok);
      cJSON_AddBoolToObject(out.get(), "done", http.done());
      cJSON_AddBoolToObject(out.get(), "reusable", http.reusable());
      cJSON_AddNumberToObject(out.get(), "status", http.status());
      cJSON_AddStringToObject(out.get(), "body", http.body().c_str());
    }
    auto req = cJSON_AddArrayToObject(out.get(), "requests");
    for (const auto &r : requests) {
      auto o = pikoo::object();
      cJSON_AddNumberToObject(o.get(), "token", double(r.token));
      cJSON_AddNumberToObject(o.get(), "scope", double(r.scope));
      cJSON_AddNumberToObject(o.get(), "deadline", double(r.deadline));
      cJSON_AddBoolToObject(o.get(), "direct_search", r.direct_search);
      cJSON_AddStringToObject(o.get(), "url", r.url.c_str());
      cJSON_AddStringToObject(o.get(), "authorization",
                              r.authorization.c_str());
      cJSON_AddStringToObject(o.get(), "body", r.body.c_str());
      cJSON_AddItemToArray(req, o.release());
    }
    auto a = cJSON_AddArrayToObject(out.get(), "replies");
    for (const auto &r : replies)
      cJSON_AddItemToArray(a, cJSON_CreateString(r.c_str()));
    auto ws = cJSON_AddArrayToObject(out.get(), "send");
    for (const auto &r : sent)
      cJSON_AddItemToArray(ws, cJSON_CreateString(r.c_str()));
    cJSON_AddBoolToObject(out.get(), "busy", backend.busy());
    cJSON_AddStringToObject(out.get(), "snapshot", store.snapshot().c_str());
    std::cout << pikoo::json(out.get()) << std::endl;
  }
}
