// SPDX-License-Identifier: Apache-2.0
// Session-owned join of two independent durable receipts. Never hold a JPEG
// here. Each SD job owns its bytes until the file service has sealed them.
using board::lcd147::Mark;
std::atomic<Mark> photo_disk{Mark::None}, photo_memory{Mark::None};
struct PhotoRecord {
  uint32_t token = 0;
  unsigned card = 0;
  pikoo::Episode entry;
  Mark disk = Mark::None;
  bool learn = false;
  uint64_t policy = 0, captured_ms = 0;
};
PhotoRecord current_record;
// The SQLite worker may still be reading the previous snapshot. Only the
// matching SD receipt replaces an entry, without mutating the shared view.
struct PendingPhoto {
  uint32_t token;
  unsigned card;
  std::shared_ptr<const pikoo::Episode> entry;
  Mark disk;
  uint64_t policy;
};
std::deque<PendingPhoto> pending_records;
void update_previews();
void begin_record(uint32_t token, uint64_t captured_ms = 0) {
  current_record = {};
  current_record.token = token;
  current_record.captured_ms = captured_ms;
  current_record.policy = family.photo_policy();
  auto &e = current_record.entry;
  unsigned char id[16];
  esp_fill_random(id, sizeof id);
  constexpr char hex[] = "0123456789abcdef";
  for (auto b : id) {
    e.photo_uid += hex[b >> 4];
    e.photo_uid += hex[b & 15];
  }
  auto stamp = time(nullptr);
  if (stamp >= 1700000000)
    e.captured_at = stamp;
  photo_disk = photo_memory = Mark::None;
}
#if PIKOO_HAS_SD
void store_original(const PhotoDisplay &shot, unsigned card) {
  auto &record = current_record;
  if (record.token != shot.photo || record.disk == Mark::Good ||
      record.disk == Mark::Busy || !shot.image || !shot.image->jpeg)
    return;
  MediaJob job(MediaJob::Photo);
  job.token = shot.photo;
  job.generation = card;
  job.image = shot.image;
  record.card = card;
  record.disk = queue_file(std::move(job)) ? Mark::Busy : Mark::Failed;
  photo_disk = record.disk;
  signal_display();
}
[[maybe_unused]] void saved_original(const MediaJob &job) {
  auto apply = [&](PhotoRecord &r) {
    if (r.token != job.token || r.disk != Mark::Busy ||
        r.card != job.generation)
      return;
    r.disk = job.ok ? Mark::Good : Mark::Failed;
    if (job.ok) {
      r.entry.file_id = job.file.id;
      r.entry.file_seal = job.file.seal;
    }
  };
  apply(current_record);
  for (auto &r : pending_records) {
    if (r.token != job.token || r.disk != Mark::Busy || r.card != job.generation)
      continue;
    r.disk = job.ok ? Mark::Good : Mark::Failed;
    if (job.ok) {
      auto updated = std::make_shared<pikoo::Episode>(*r.entry);
      updated->file_id = job.file.id;
      updated->file_seal = job.file.seal;
      r.entry = std::move(updated);
      update_previews();
    }
    break;
  }
  if (job.token == current_record.token) {
    photo_disk = current_record.disk;
    signal_display();
  }
}
#endif

void update_previews() {
  std::vector<std::shared_ptr<const pikoo::Episode>> entries;
  entries.reserve(pending_records.size());
  for (auto &r : pending_records)
    if (family.accepts_photo(*r.entry,r.policy)) entries.push_back(r.entry);
  family.pending_photos(std::move(entries));
}
void archive_tick() {
  static uint64_t policy = 0;
  if (policy != family.photo_policy()) {
    policy = family.photo_policy();
    update_previews();
  }
  while (!pending_records.empty()) {
    auto &r = pending_records.front();
    if (r.disk == Mark::Busy)
      return;
    bool ok = false;
    if (family.photo_pending()) {
      if (!pikoo::poll_photo_memory(ok)) {
        family.watch_photo(now());
        return;
      }
      family.finish_photo(ok);
      family.pump();
    } else {
      if (family.busy() || !photo_write_idle()) return;
      pikoo::StoreOp op(pikoo::StoreOp::Apply);
      auto candidate = *r.entry;
      if (family_ready && family.accepts_photo(candidate, r.policy) &&
          family.stage_photo(candidate, op)) {
        if (pikoo::queue_photo_memory(std::move(op))) {
          family.watch_photo(now());
          return;
        }
        family.finish_photo(false);
      }
    }
    if (r.token == current_record.token) {
      photo_memory = ok ? Mark::Good : Mark::Failed;
      signal_display();
    }
    pending_records.pop_front();
    update_previews();
  }
}
void archive_observation(const PhotoDisplay &shot,
                         const pikoo::Episode &details, uint64_t received_ms = 0) {
  auto &r = current_record;
  if (!shot.photo || r.token != shot.photo)
    return;
#if PIKOO_HAS_SD
  // Only store a new shot after successful analysis. Reuse signed album files.
  if (r.disk == Mark::None)
    store_original(shot, r.card);
#else
  photo_disk = Mark::Failed;
#endif
  if (!r.learn || !family.can_learn() || !family.accepts_photo(r.entry,r.policy))
    return;
  // Re-analysing a signed file during the same call supersedes its
  // uncommitted observation. Never replace the transaction in flight.
  auto superseded = pending_records.end();
  if (r.disk == Mark::Good && r.entry.file_id && !r.entry.file_seal.empty()) {
    for (auto it = pending_records.begin(); it != pending_records.end(); ++it) {
      if (it == pending_records.begin() && family.photo_pending()) continue;
      if (it->card == r.card && it->entry->file_id == r.entry.file_id &&
          it->entry->file_seal == r.entry.file_seal) {
        if (it->policy == r.policy) r.entry.photo_uid = it->entry->photo_uid;
        superseded = it;
        break;
      }
    }
  }
  auto bytes = [](const pikoo::Episode &e) {
    size_t n = sizeof(e) + sizeof(PendingPhoto) + 160; // UID, seal, control block
    for (auto s : {&e.id, &e.title, &e.goal, &e.summary, &e.description, &e.progress, &e.status})
      n += s->capacity() + 1;
    for (auto list : {&e.tags, &e.characters}) {
      n += list->capacity() * sizeof(std::string);
      for (auto &s : *list) n += s.capacity() + 1;
    }
    return n;
  };
  auto &entry = r.entry;
  // A cold offline shutter may precede the first SNTP synchronization.
  // Backdate only new shots from this boot, never a reopened album image.
  if (!entry.captured_at && r.captured_ms && received_ms >= r.captured_ms) {
    const auto elapsed = (received_ms - r.captured_ms) / 1000;
    const auto captured = int64_t(time(nullptr)) - int64_t(elapsed);
    if (captured >= 1700000000 && captured <= 4102444800LL)
      entry.captured_at = captured;
  }
  entry.goal = details.goal;
  entry.title = details.title;
  entry.summary = details.summary;
  entry.description = details.description;
  entry.progress = details.progress;
  entry.tags = details.tags;
  entry.characters = details.characters;
  entry.status = "completed";
  auto snapshot = std::make_shared<const pikoo::Episode>(entry);
  size_t total = bytes(*snapshot);
  for (auto it = pending_records.begin(); it != pending_records.end(); ++it)
    if (it != superseded) total += bytes(*it->entry);
  if (!family_ready || (pending_records.size() >= pikoo::StoreOp::DraftLimit && superseded == pending_records.end()) ||
      total > pikoo::StoreOp::DraftKiB * 1024) {
    photo_memory = Mark::Failed;
    signal_display();
    return;
  }
  if (superseded != pending_records.end()) pending_records.erase(superseded);
  photo_memory = Mark::Busy;
  pending_records.push_back({r.token, r.card, std::move(snapshot), r.disk, r.policy});
  update_previews();
  archive_tick();
}
