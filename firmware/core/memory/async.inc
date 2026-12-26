// SPDX-License-Identifier: Apache-2.0
// Session owns the queue and callbacks. The SQLite worker receives a private
// projected header, never the live store, raw transcript or device handles.
struct FamilyStore::Request {
  uint64_t session_id, revision;
  Work work;
  Done done;
  std::function<bool()> valid;
  std::unique_ptr<FamilyStore> view;
  std::string result;
  bool automatic = false;
  unsigned prior_errors = 0;
  uint64_t prior_policy = 0;
  std::atomic<bool> complete{false};
};
void FamilyStore::revoke(const std::string &id) {
  revoked_.emplace_back(++photo_policy_, id);
  if (revoked_.size() > 64) {
    revoked_all_ = revoked_.front().first;
    revoked_.pop_front();
  }
}
bool FamilyStore::accepts_photo(const Episode &e, uint64_t stamp) const {
  if (stamp < revoked_all_) return false;
  for (auto &item : revoked_)
    if (item.first > stamp && (item.second == e.id ||
        (!e.file_seal.empty() && item.second == "file/" + e.file_seal) ||
        item.second == "match/" + lower_ascii(e.goal) ||
        item.second == "match/" + lower_ascii(e.title))) return false;
  return true;
}
void FamilyStore::submit(Work work, Done done, bool automatic,
                         std::function<bool()> valid) {
  if (!executor_) {
    read_failed_ = false;
    auto value = work(*this);
    done(value);
    return;
  }
  if (overdue_ || pending_.size() >= (automatic ? 6u : 10u)) {
    ++save_errors;
    done(error("storage_busy"));
    return;
  }
  auto r = std::make_shared<Request>();
  r->session_id = session_id_;
  r->revision = revision_;
  r->work = std::move(work);
  r->done = std::move(done);
  r->valid = std::move(valid);
  r->automatic = automatic;
  auto it = pending_.end();
  if (!automatic) it = std::find_if(pending_.begin(),pending_.end(),
                                    [](auto &p){return p->automatic;});
  pending_.insert(it,std::move(r));
  pump();
}
void FamilyStore::watch_photo(uint64_t at) {
  if (!photo_pending() || overdue_) return;
  if (!photo_deadline_) photo_deadline_ = at + 15000;
  if (at < photo_deadline_) return;
  // Ownership stays with the worker. Only queued work that has not started
  // may be rejected. Never submit the same photo twice after a timeout.
  overdue_ = true;
  auto waiting = std::move(pending_);
  pending_.clear();
  for (auto &r : waiting)
    if (!r->valid || r->valid()) r->done(error("storage_busy"));
}
void FamilyStore::pump() {
  if (running_) {
    if (!running_->complete.load()) return;
    auto r = std::move(running_);
    auto &v = *r->view;
    // Never copy conversation state back across a connection or a clear.
    if (v.data_) data_ = std::move(v.data_);
    if (v.suppress_ && r->session_id==session_id_) suppress_ = true;
    revision_ += v.revision_ - r->revision;
    save_errors += v.save_errors - r->prior_errors;
    if (v.revoked_all_ > r->prior_policy) revoked_all_ = ++photo_policy_;
    for (auto &item : v.revoked_) revoke(item.second);
    if (r->session_id == session_id_) {
      if (v.cleared_) clear_context();
      offered_ |= v.offered_;
      if (!v.focus_.empty()) focus_ = std::move(v.focus_);
    }
    if (!r->valid || r->valid()) r->done(r->result);
  }
  while (!running_ && !photo_pending() && !pending_.empty()) {
    auto r = pending_.front();
    pending_.pop_front();
    if (r->valid && !r->valid()) continue;
    if (r->automatic && (!can_learn() || r->revision != revision_)) {
      r->done(error("cancelled"));
      continue;
    }
    r->revision = revision_;
    r->view = std::make_unique<FamilyStore>(Commit{});
    auto &v = *r->view;
    v.data_ = copy(data_.get());
    if (!v.data_) { r->done(error("storage_failed")); continue; }
    v.revision_ = revision_;
    v.photo_policy_ = r->prior_policy = photo_policy_;
    v.save_errors = r->prior_errors = save_errors;
    v.summaries = summaries;
    v.summary_errors = summary_errors;
    v.summary_busy = summary_busy;
    v.offered_ = offered_;
    v.suppress_ = suppress_;
    v.timezone_ = timezone_;
    v.focus_ = focus_;
    if (!r->automatic) v.previews_ = previews_;
    running_ = r;
    if (!executor_([r](MemoryStore run) {
      auto &view = *r->view;
      if (!run) {
        r->result = error("storage_failed");
        r->complete = true;
        return;
      }
      view.storage_ = [run,&view,automatic=r->automatic](StoreOp &op) {
        op.staged = automatic && op.mode == StoreOp::Apply;
        if (view.read_failed_ && op.mode == StoreOp::Apply) return false;
        bool ok = run(op);
        // A lost acknowledgement is not permission to replay an operation.
        // Only accept a matching new durable receipt AND expected header.
        if (!ok && op.mode == StoreOp::Apply && !op.staged) {
          auto after = parse(op.base), before = parse(op.previous);
          auto calls = field(after.get(), "calls");
          auto n = cJSON_GetArraySize(calls);
          auto last = n ? cJSON_GetArrayItem(calls, n-1) : nullptr;
          const auto id = text(last, "id");
          if (!id.empty() && !by_id(field(before.get(), "calls"), id)) {
            StoreOp probe(StoreOp::Base);
            if (run(probe)) {
              auto actual = parse(probe.base);
              ok = cJSON_Compare(actual.get(), after.get(), true);
            }
          }
        }
        if (!ok && op.mode != StoreOp::Apply) view.read_failed_=true;
        return ok;
      };
      r->result = r->work(view);
      view.storage_ = {};
      if (view.read_failed_) r->result = error("storage_failed");
      r->complete = true;
    })) {
      running_.reset();
      ++save_errors;
      r->done(error("storage_busy"));
    }
  }
}
