// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_agent.hpp"
#include "pikoo_product.hpp"
namespace pikoo {
// One HTTP client can serve different operations on the same origin.
// Select the retry policy and telemetry by operation, never by URL.
enum class HttpPurpose { Backend, Search, LiveTicket };
struct HttpRequest {
  uint64_t token = 0, deadline = 0;
  std::string url, authorization, body;
  uint64_t scope = 0; // Stable across HTTP rounds; changes on new delegation.
  bool retry_transport = true;
  HttpPurpose purpose = HttpPurpose::Backend;
  bool direct_search = false;
};
struct HttpResult {
  uint64_t token = 0;
  int status = 0;
  std::string body;
};
HttpRequest summary_request(const AgentConfig &, uint64_t token,
                            const std::string &evidence, uint64_t now);
std::string summary_answer(const HttpResult &);
class ToolRegistry {
public:
  using Executor =
      std::function<void(const std::string &, const std::string &, uint64_t)>;
  using Available = std::function<bool()>;
  using Describe = std::function<void(cJSON *)>;
  bool add(const std::string &definition, Executor executor,
           Available available = {}, Describe describe = {});
  Json schemas() const;
  size_t size() const { return tools_.size(); }
  bool contains(const std::string &name, size_t first = 0) const;
  bool execute(const std::string &name, const std::string &id,
               const std::string &arguments, uint64_t now) const;

private:
  struct Tool {
    std::string name, definition;
    Executor executor;
    Available available;
    Describe describe;
  };
  std::vector<Tool> tools_;
};
// Invoked only by the session task. Network workers never touch FamilyStore.
class BackendAgent {
public:
  using Request = std::function<void(HttpRequest)>;
  using Reply = std::function<void(const std::string &, const std::string &)>;
  using Progress =
      std::function<void(const std::string &, const std::string &)>;
  BackendAgent(FamilyStore &store, Request request, Reply reply,
               Progress progress = {});
  void protect(bool storage_ready, std::function<std::string()> skills = {}) {
    storage_ready_ = storage_ready;
    skills_ = std::move(skills);
  }
  void configure(const AgentConfig &config);
  // Only the successful final answer can produce a document. Driver chooses
  // path, key and sequence; service text is never a file-system operation.
  std::function<unsigned()> media_generation;
  std::function<bool(WorkProduct, const std::string &, unsigned, uint64_t)>
      submit_work;
  void work_saved(uint64_t token, bool ok);
  bool register_memory_tools();
  bool register_clock_tool(ToolRegistry::Available ready);
  bool register_search_tools(ToolRegistry::Available ready);
  void start(const std::string &id, const std::string &history, uint64_t now);
  void complete(const HttpResult &result, uint64_t now);
  void tick(uint64_t now);
  void cancel();
  void end_session() {
    cancel();
    pending_clear_.clear();
    pending_id_.clear();
    confirm_until_ = 0;
  }
  void network_unavailable();
  bool busy() const { return !id_.empty(); }
  uint64_t token() const { return token_; }
  uint64_t scope() const { return busy() ? scope_ : 0; }
  uint64_t deadline() const { return deadline_; }
  uint64_t begin_task() { return ++task_; }
  uint64_t task() const { return task_; }
  uint64_t task_ = 0;
  ToolRegistry &tools() { return tools_; }
  // Extensions deliver results on the session task with the captured token.
  bool complete_tool(uint64_t token, const std::string &id,
                     const std::string &value, uint64_t now);

private:
  struct Call {
    std::string id, name, arguments;
  };
  enum class Waiting { Llm, Search, Extract } waiting_ = Waiting::Llm;
  void llm(uint64_t now);
  void advance(uint64_t now);
  void search(const std::string &name, const std::string &arguments,
              uint64_t now);
  void result(const std::string &value, uint64_t now);
  void record_body_receipt(const std::string &name, const std::string &value);
  void finish(const std::string &message);
  void reference(const std::string &);
  void continue_start(uint64_t now);
  bool selected_photo_ = false;
  void prepare_turn();
  bool storage_ready_ = true;
  bool document_requested_ = false;
  unsigned media_ = 0;
  std::string waiting_work_;
  bool work_error_ = false;
  std::string pending_clear_, pending_id_, clear_grant_;
  uint64_t confirm_until_ = 0;
  std::function<std::string()> skills_;
  std::string user_, weather_date_, weather_city_, city_context_, default_city_;
  FamilyStore &store_;
  Request request_;
  Reply reply_;
  Progress progress_;
  AgentConfig config_;
  ToolRegistry tools_;
  std::string id_;
  Json input_{nullptr, cJSON_Delete};
  std::vector<Call> calls_;
  std::vector<std::string> body_receipts_;
  size_t call_ = 0;
  unsigned rounds_ = 0;
  uint64_t token_ = 0, deadline_ = 0, scope_ = 0;
};
} // namespace pikoo
