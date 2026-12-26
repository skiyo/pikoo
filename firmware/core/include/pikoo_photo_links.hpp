// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_agent.hpp"

namespace pikoo {
// One owner (Session). Metadata only, after a durable, verified SD receipt.
// No background service, nearest-topic lookup or retry after an uncertain write.
class PhotoLinks {
 public:
  static constexpr unsigned Limit=32;
  struct Receipt {
    EpisodePhoto photo;
    PhotoTarget target;
    unsigned card=0, token=0;
  };
  using Mounted=std::function<bool(unsigned)>;
  using Done=std::function<void(const Receipt &,bool)>;
  bool enqueue(Receipt r) {
    if (!r.card || !r.token || !r.target.turn || !r.target.revision || r.target.id.empty() ||
        r.photo.episode_id!=r.target.id || !r.photo.file_id || r.photo.file_seal.size()!=64 ||
        r.photo.photo_uid.size()!=32 || count()>=Limit) return false;
    for (auto &entry:queue_)
      if (r.token==entry.token || r.photo.photo_uid==entry.photo.photo_uid ||
          r.photo.file_seal==entry.photo.file_seal) return false;
    queue_.push_back(std::move(r));
    return true;
  }
  unsigned count() const { return unsigned(queue_.size())+running_; }
  void cancel(const std::string &seal) {
    for (auto &r:queue_) if (r.photo.file_seal==seal) r.card=0;
  }
  // Invoke only in an idle window after any ordinary draft has drained.
  void tick(FamilyStore &store, const Mounted &mounted, const Done &done) {
    if (running_ || store.busy()) return;
    while (!queue_.empty()) {
      auto r=std::move(queue_.front());
      queue_.pop_front();
      Episode parent;
      parent.id=r.target.id;
      parent.file_seal=r.photo.file_seal;
      if (!r.card || !mounted(r.card) || !store.can_learn() ||
          !store.accepts_photo(parent,r.target.policy)) {
        done(r,false);
        continue;
      }
      auto entry=std::make_shared<const Receipt>(std::move(r));
      running_=true;
      store.submit([entry,mounted](FamilyStore &v){
        return mounted(entry->card) && v.link_photo(entry->photo,entry->target.revision)
                   ? std::string{} : std::string("not_linked");
      },[this,entry,done](const std::string &error){
        running_=false;
        done(*entry,error.empty());
      },true);
      return;
    }
  }
 private:
  std::deque<Receipt> queue_;
  bool running_=false;
};
} // namespace pikoo
