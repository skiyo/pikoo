// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "cJSON.h"
#include "pikoo_config.hpp"
#include "pikoo_store.hpp"
#include "pikoo_photo_target.hpp"

#include <atomic>
#include <deque>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace pikoo {
using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;
Json object();
Json parse(const std::string &text);
std::string json(const cJSON *value);
std::string text(const cJSON *value, const char *key);
const cJSON *field(const cJSON *value, const char *key);

std::string profile_for_turn(const std::string &profile,
                             const std::string &user);
std::string private_context_for_turn(const AgentConfig &, const std::string &user);
struct Episode {
  std::string id, goal, title, summary, progress, status = "unknown";
  std::vector<std::string> characters, tags;
  unsigned revision = 0, sessions = 1;
  long long updated = 0;
  // An optional observation belongs to an ordinary episode. No path or JPEG.
  std::string photo_uid{}, file_seal{}, description{};
  unsigned file_id = 0;
  long long captured_at = 0;
  int query_score = -1; // advisory, never serialized
  std::string observation() const;
};
class FamilyStore {
public:
  using Commit = std::function<bool(const std::string &)>;
  static constexpr size_t Capacity = 48 * 1024;
  explicit FamilyStore(Commit commit);
  using Work = std::function<std::string(FamilyStore &)>;
  using Done = std::function<void(const std::string &)>;
  using Executor = std::function<bool(std::function<void(MemoryStore)>)>;
  void executor(Executor run) { executor_ = std::move(run); }
  bool asynchronous() const { return bool(executor_); }
  bool busy() const { return running_ || !pending_.empty(); }
  size_t backlog() const { return pending_.size() + bool(running_); }
  bool unavailable() const { return read_failed_; }
  void submit(Work, Done, bool automatic = false,
              std::function<bool()> valid = {});
  void pump();
  bool accepts_photo(const Episode &, uint64_t policy) const;
  void pending_photos(std::vector<std::shared_ptr<const Episode>> photos) { previews_ = std::move(photos); }
  bool attach(MemoryStore);
  bool load(const std::string &snapshot);
  std::string snapshot() const;
  std::string call(const std::string &id, const std::string &name,
                   const std::string &arguments);
  std::string memory_for_turn(const std::string &user, const std::string &id,
                              const std::string &name, const std::string &args);
  // One session-task writer. Every correction also invalidates outstanding
  // jobs.
  uint64_t revision() const { return revision_; }
  bool automatic() const;
  unsigned summaries = 0, summary_errors = 0, save_errors = 0;
  bool summary_busy = false;
  void set_timezone(const std::string &zone) { timezone_ = zone; }
  void focus(const std::string &key) { focus_ = key; }
  bool put_episode(Episode &e);
  static Episode lookup_photo(const MemoryStore &read, const std::string &seal,
                              unsigned file_id);
  Episode photo(const std::string &seal, unsigned file_id) const {
    return lookup_photo(storage_, seal, file_id);
  }
  uint64_t photo_policy() const { return photo_policy_; }
  bool link_photo(const EpisodePhoto &, unsigned revision);
  bool unlink_photo(const std::string &id, unsigned revision,
                    const std::string &seal, unsigned file_id);
  bool stage_photo(Episode &e, StoreOp &batch);
  void finish_photo(bool committed);
  void watch_photo(uint64_t at);
  uint64_t photo_deadline() const { return overdue_ ? 0 : photo_deadline_; }
  bool photo_overdue() const { return overdue_; }
  bool photo_pending() const { return photo_sequence_ != 0; }
  bool erase_episode(const std::string &id, unsigned expected_revision = 0);
  std::vector<Episode> episodes(const std::string &term = {},
                                bool unfinished = false, bool offer = false,
                                const std::string &key = {},
                                long long day = 0) const;
  std::string recall(const std::string &user, bool invite = false,
                     Episode *selected = nullptr, bool strict = false) const;
  std::string manage(const std::string &user, const std::string &id,
                     bool confirmed);
  std::string maintenance(const std::string &command);
  void block_learning() {
    revoked_all_ = ++photo_policy_;
    ++revision_;
    suppress_ = true;
  }
  void begin_session() {
    ++session_id_;
    ++revision_;
    suppress_ = false;
    offered_ = false;
    focus_.clear();
  }
  bool can_learn() const { return automatic() && !suppress_; }
  bool invite(const std::string &user);
  std::string facts_for_turn(const std::string &user);
  bool remember_turn(const std::string &role, const std::string &content,
                     bool append = false);
  void extend_input(const std::string &prior, const std::string &ordered,
                    const std::string &incoming);
  bool clear_context();
  void standby(uint64_t now);
  void expire(uint64_t now);
  uint64_t context_deadline() const { return expire_at_; }
  void resume(uint64_t now) {
    expire(now);
    expire_at_ = 0;
  }
  Json history(size_t limit = 24) const;

private:
  std::string memory(const std::string &, const std::string &, const cJSON *);
  struct Request;
  Executor executor_;
  std::deque<std::shared_ptr<Request>> pending_;
  std::shared_ptr<Request> running_;
  uint64_t session_id_ = 0, revoked_all_ = 0;
  std::deque<std::pair<uint64_t, std::string>> revoked_;
  std::vector<std::shared_ptr<const Episode>> previews_;
  mutable bool read_failed_ = false;
  bool cleared_ = false;
  void revoke(const std::string &);
  MemoryStore storage_;
  bool project(StoreOp query, bool episode = false);
  bool save(Json next, const std::string &clear = {});
  Json data_;
  Commit commit_;
  std::vector<std::pair<std::string, std::string>> working_;
  uint64_t expire_at_ = 0, revision_ = 0;
  int photo_sequence_ = 0;
  uint64_t photo_deadline_ = 0;
  bool overdue_ = false;
  uint64_t photo_policy_ = 0;
  bool suppress_ = false, offered_ = false;
  std::string focus_, timezone_ = "Asia/Shanghai";
};

// Called only on the session task, including playback observations. HTTP
// workers receive the narrowly scoped request, never a FamilyStore pointer.
class MemoryManager {
public:
  explicit MemoryManager(FamilyStore &store) : store_(store) {}
  // Only a camera-equipped call with an authorized mount opts in.
  void allow_links(bool enabled) {
    links_ = enabled;
    clear_photo_target();
  }
  void clear_photo_target();
  std::shared_ptr<const PhotoTarget> photo_target() const {
    std::unique_lock<std::mutex> lock(photo_mutex_, std::try_to_lock);
    return lock ? photo_target_ : nullptr;
  }
  void begin(unsigned rate, bool enabled, const std::string &profile = {});
  void stop();
  void addressed(const std::string &user);
  void transcript(const cJSON *event, uint64_t now);
  void queued(uint32_t epoch, size_t samples, bool voiced, uint64_t now);
  void played(uint32_t epoch, size_t pending, uint64_t now,
              bool closing = false);
  void interrupt();
  bool take(std::string &evidence, uint64_t &token);
  bool active(uint64_t token) const;
  void complete(uint64_t token, const std::string &answer);
  void abandon();
  void cancel(uint64_t token) {
    if (token && token == ticket_) abandon();
  }

private:
  void reset_turn();
  void checkpoint(const std::string &played, bool partial);
  struct Fragment {
    std::string text;
    uint64_t end;
  };
  FamilyStore &store_;
  bool enabled_ = false, timing_ = true, addressed_ = false;
  unsigned rate_ = 0, requests_ = 0;
  uint32_t epoch_ = UINT32_MAX;
  uint64_t queued_ = 0, first_ = 0, voiced_end_ = 0, last_at_ = 0;
  uint64_t start_ms_ = 0, last_ms_ = 0, generation_ = 0, ticket_ = 0,
           next_ticket_ = 0;
  uint64_t turn_revision_ = 0, turn_number_ = 0;
  size_t bytes_ = 0;
  void select_photo_target(const std::string &, unsigned);
  uint64_t photo_epoch_ = 0;
  bool links_ = false, photo_turn_ = false;
  mutable std::mutex photo_mutex_;
  std::shared_ptr<const PhotoTarget> photo_target_;
  std::string question_, evidence_, last_id_, part_id_;
  std::vector<std::string> private_names_;
  std::vector<Fragment> parts_;
  std::set<std::string> seen_;
  Episode draft_;
};

// Only the coordinator can offer a completed observation to Live. Images,
// credentials and the HTTP envelope never cross this boundary.
struct VisionResult {
  uint32_t camera_session = 0, photo_id = 0, request_id = 0;
  std::string question, observation;
  int http_status = 0;
  uint32_t elapsed_ms = 0;
  Episode details{};
};

class LiveAgent {
public:
  struct Output {
    std::function<bool(const std::string &)> send;
    std::function<void(unsigned)> ready;
    std::function<void(const std::string &)> audio;
    std::function<void(int)> failed;
    std::function<void(const char *)> diagnostic = [](const char *) {};
    std::function<void()> interrupt = [] {};
    std::function<void()> interrupt_ack = [] {};
    std::function<void()> interrupt_resume = [] {};
    std::function<void(const std::string &, const std::string &, uint64_t)>
        delegate = [](const std::string &, const std::string &, uint64_t) {};
    std::function<void()> cancel = [] {};
  };

  LiveAgent(FamilyStore &store, Output output);
  MemoryManager memory;
  bool memory_enabled = true;
  std::function<std::string()> capabilities_;
  std::function<void(uint64_t)> drain_progress = [](uint64_t) {};
  void configure(const AgentConfig &config) {
    config_ = config;
    store_.set_timezone(config.timezone);
  }
  void start(uint64_t now, bool greet, unsigned rate = Rate,
             bool button_call = false, bool reader = false);
  bool submit_observation(const VisionResult &result, bool speak = true);
  void clear_observation(bool notify = false);
  bool sending_photo_detail() const { return sending_detail_; }
  bool observation_accepted() const { return observation_accepted_; }
  bool observation_failed() const { return observation_failed_; }
  bool can_announce(uint64_t at) const {
    return ready_ && !reader_ && !farewell_at_ && interrupt_event_.empty() &&
           !working() && !recent_input(at) &&
           (!last_text_at_ || at >= last_text_at_ + 900);
  }
  bool read_page(const std::string &);
  void result(const std::string &id, const std::string &content);
  std::string task_history() const;
  std::string recent_visual_question(uint64_t now) const;
  bool announce(bool farewell, bool wake_available = false, bool brief_opening = false);
  void yield_opening();
  void interrupt(uint64_t now, bool button = true);
  void body_progress(const std::string &receipt);
  void receive(const std::string &message, uint64_t now);
  void tick(uint64_t now);
  bool sleep_due(uint64_t now, bool playing) const;
  bool farewell_due(uint64_t now, bool playing) const;
  uint64_t last_addressed_at() const { return addressed_at_; }
  bool recent_output_text(uint64_t at) const {
    return spoken_text_at_ && at >= spoken_text_at_ && at - spoken_text_at_ < 1500;
  }
  bool recent_input(uint64_t now) const {
    return input_at_ && now >= input_at_ && now - input_at_ < 1800;
  }
  bool working() const { return !delegation_.empty(); }
  void reset();
  void flush_context();
  static constexpr size_t MessageLimit = 64 * 1024;
  static constexpr unsigned Rate = 16000;

private:
  std::string send(Json event, bool optional = false);
  std::string opening_event_, yield_event_;
  void dispatch(uint64_t now);
  bool local_recall(const std::string &id);
  void classify(const cJSON *message, uint64_t now);
  FamilyStore &store_;
  Output output_;
  AgentConfig config_;
  std::string delegation_;
  std::string body_turn_, local_body_id_, local_body_provider_,
      local_body_result_;
  uint64_t body_turn_at_ = 0, body_routed_serial_ = 0, last_text_at_ = 0;
  uint64_t spoken_text_at_ = 0;
  std::set<std::string> seen_delegations_;
  std::vector<std::string> delegation_order_;
  uint64_t addressed_serial_ = 0, dispatched_serial_ = 0;
  uint64_t delegation_at_ = 0, addressed_at_ = 0;
  std::set<std::string> event_types_;
  struct Input {
    std::string id, fragment;
    uint64_t at;
    bool stop_phrase;
    uint32_t spoken;
  };
  // Preserve arrival order for decision IDs. Only order the text already
  // covered by a decision, never an unclassified fragment after its source.
  struct WordOrder {
    struct Part { uint32_t start; unsigned bytes; };
    std::vector<Part> suffix;
    void append(std::string &line, const std::string &word, uint32_t start);
  } window_order_, turn_order_;
  std::vector<Input> inputs_;
  std::string last_utterance_, photo_observation_, observation_event_;
  std::string previous_weather_turn_;
  uint32_t observation_session_ = 0, observation_request_ = 0;
  bool observation_accepted_ = false, observation_failed_ = false;
  bool observation_spoken_ = false;
  std::string detail_event_, detail_tail_;
  bool sending_detail_ = false;
  void send_detail();
  std::vector<std::string> old_photo_events_;
  void retire_photo_event(std::string &id);
  uint64_t utterance_at_ = 0;
  std::string input_window_;
  std::string interrupt_event_;
  uint64_t effective_ = 0, farewell_at_ = 0, audio_at_ = 0;
  uint64_t serial_ = 0, expires_at_ = 0;
  uint64_t interrupt_at_ = 0;
  uint64_t input_at_ = 0;
  uint64_t interrupt_context_end_ = 0;
  unsigned rate_ = Rate;
  bool greeting_ = false, ready_ = false, reader_ = false;
  bool awaiting_new_speech_ = false;
};

// Convert complete pairs of 16 kHz microphone samples to 24 kHz. Keep the
// fractional position across packets without introducing an extra full packet.
class LiveUpload24k {
public:
  void reset() { have_previous_ = false; }
  size_t convert(const int16_t *input, size_t count, int16_t *out);

private:
  int16_t previous_ = 0;
  bool have_previous_ = false;
};

bool safe_header(const std::string &value);

int connect_status(const std::string &headers);
} // namespace pikoo
