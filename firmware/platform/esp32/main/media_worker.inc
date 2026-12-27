// SPDX-License-Identifier: Apache-2.0
// The SD worker is the sole card owner. Every pending request is bound to
// one mount generation, including writes queued before an extension change.
std::atomic<bool> sd_enabled{false}, sd_ready{false};
#if PIKOO_HAS_SD
TaskHandle_t sd_worker = nullptr;
std::atomic<uint64_t> sd_bytes{0}, sd_free{0};
std::atomic<esp_err_t> sd_error{ESP_OK};
std::atomic<uint32_t> sd_request{0}, sd_completed{0};
std::atomic<bool> sd_probe{false};
std::atomic<unsigned> sd_retries{0}, sd_disconnects{0};
void check_media() {
  if (!sd_enabled || !sd_worker || sd_probe.exchange(true)) return;
  xTaskNotifyGive(sd_worker);
}
std::atomic<const char *> last_file_error{"none"};
std::atomic<bool> files_allowed{false}, files_ready{false};
std::atomic<unsigned> file_generation{1}, metadata_names{0};
std::atomic<uint64_t> writing_token{0};
#include "media_job.inc"
std::mutex media_lock;
std::deque<MediaJob> media_jobs, media_results;
std::atomic<bool> media_pending{false};
unsigned current_card() {
  return sd_enabled && sd_ready && files_ready &&
                 sd_request == sd_completed.load()
             ? file_generation.load()
             : 0;
}
bool queue_file(MediaJob job) {
  if (!sd_worker || !job.generation || current_card() != job.generation)
    return false;
#if PIKOO_MOMENTS
  if (job.kind == MediaJob::Photo) {
    if (job.token != job.capture.serial || job.generation != job.capture.card ||
        !snapshots.submit(std::move(job.capture))) return false;
    xTaskNotifyGive(sd_worker);
    return true;
  }
#endif
  std::lock_guard<std::mutex> guard(media_lock);
  if (media_jobs.size() + media_results.size() >= 4)
    return false;
  media_jobs.push_back(std::move(job));
  xTaskNotifyGive(sd_worker);
  return true;
}
bool save_work(pikoo::WorkProduct work, const std::string &request,
               unsigned card, uint64_t token) {
  MediaJob job(MediaJob::Work);
  job.token = token;
  job.generation = card;
  job.file.kind = pikoo::FileService::folder(request);
  job.file.title = std::move(work.title);
  job.content = std::move(work.body);
  writing_token = token;
  return !muted && !stop_request && !voice_exit && !local_wake_test() &&
         queue_file(std::move(job));
}
bool media_key(pikoo::FileService::Key &key) {
  nvs_handle_t h;
  if (nvs_flash_init_partition("agent_secret") != ESP_OK ||
      nvs_open_from_partition("agent_secret", "file_key", NVS_READWRITE, &h) !=
          ESP_OK)
    return false;
  size_t n = key.size();
  auto rc = nvs_get_blob(h, "hmac", key.data(), &n);
  if (rc == ESP_ERR_NVS_NOT_FOUND) {
    esp_fill_random(key.data(), key.size());
    rc = nvs_set_blob(h, "hmac", key.data(), key.size());
    if (rc == ESP_OK)
      rc = nvs_commit(h);
  }
  nvs_close(h);
  return rc == ESP_OK && n == key.size();
}
void read_file_consent() {
  nvs_handle_t h;
  uint8_t value = 0;
  if (nvs_open("extensions", NVS_READONLY, &h) == ESP_OK) {
    if (nvs_get_u8(h, "files", &value) == ESP_OK)
      files_allowed = value == 1;
    nvs_close(h);
  }
}
bool set_file_consent(bool allow) {
  nvs_handle_t h;
  if (nvs_open("extensions", NVS_READWRITE, &h) != ESP_OK)
    return false;
  bool ok = nvs_set_u8(h, "files", allow) == ESP_OK && nvs_commit(h) == ESP_OK;
  nvs_close(h);
  if (ok) {
    files_allowed = allow;
    files_ready = false;
    ++sd_request;
    if (sd_worker)
      xTaskNotifyGive(sd_worker);
  }
  return ok;
}
// The SD task may use PSRAM. NVS can disable the cache, so keep all key
// access on an internal stack, without retaining another key between mounts.
bool mount_key(pikoo::FileService::Key &key) {
  // key is local to update_sd. Inspect the actual stack even on fallback.
  if (esp_ptr_internal(&key)) return media_key(key);
  struct Result {
    pikoo::FileService::Key bytes{};
    ~Result() { mbedtls_platform_zeroize(bytes.data(), bytes.size()); }
  };
  auto result = std::make_shared<Result>();
  if (!pikoo::mount_flash_io([result] { return media_key(result->bytes); }))
    return false;
  key = result->bytes;
  return true;
}
void update_sd(void *) {
  std::unique_ptr<pikoo::FileService> files;
  uint32_t last = UINT32_MAX;
  uint64_t owner = 0;
  bool failed = false;
#if PIKOO_MOMENTS
  pikoo::PhotoCheck uncertain;
#endif
  auto present = [&] {
    if (failed || !board::sd_present()) failed = true;
    return !failed;
  };
  auto available = [&] {
    return sd_enabled && files_allowed && last == sd_request.load() &&
           (!owner || (owner == writing_token && !stop_request && !voice_exit &&
                       !muted)) &&
           present();
  };
  auto disconnect = [&] {
    ++sd_disconnects;
    metadata_names = 0;
    sd_ready = files_ready = false;
    files.reset();
    ++file_generation;
    board::sd_unmount();
    sd_error = ESP_ERR_NOT_FOUND;
    sd_bytes = sd_free = 0;
    history.note(now(), "sd_detached");
  };
  // A retry can recover a probe or mount, never replay a file mutation.
  auto retry = [&](auto attempt) {
    for (unsigned ms : {0u, 250u, 1000u, 3000u}) {
      if (ms) {
        ++sd_retries;
        vTaskDelay(pdMS_TO_TICKS(ms));
      }
      if (last != sd_request.load() || !sd_enabled) break;
      if (attempt()) return true;
    }
    return false;
  };
  while (true) {
    std::optional<MediaJob> task;
    {
      std::lock_guard<std::mutex> lock(media_lock);
      if (!media_jobs.empty()) {
        task.emplace(std::move(media_jobs.front()));
        media_jobs.pop_front();
      }
    }
#if PIKOO_MOMENTS
    if (!task) {
      pikoo::camera::Snapshot next;
      if (snapshots.take(next)) {
        task.emplace(MediaJob::Photo);
        task->token = next.serial;
        task->generation = next.card;
        task->capture = std::move(next);
      }
    }
#endif
    const auto request = sd_request.load();
    const bool probe = sd_probe.exchange(false);
    if (!task && !probe && request == last) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      continue;
    }
    PowerManager::Lease lease(power, PowerManager::Sd);
#if PIKOO_MOMENTS
    if (!files_allowed) uncertain.clear();
#endif
    if (last != request) {
      sd_ready = files_ready = false;
      files.reset();
      ++file_generation;
      metadata_names = 0;
      last = request;
      sd_error = board::sd_unmount();
      sd_free = sd_bytes = 0;
    }
    // A replaced SD card starts unselected. CMD13 must succeed with the
    // original RCA before any I/O. Only this worker initializes/selects cards.
    if (sd_ready && !retry(board::sd_present)) disconnect();
    failed = false;
    if (sd_enabled && !sd_ready && !task && last == sd_request.load()) {
      uint64_t bytes = 0;
      const bool mounted = retry([&] {
        sd_error = board::sd_mount(bytes);
        return sd_error == ESP_OK;
      });
      sd_ready = mounted && sd_enabled && last == sd_request.load();
      if (sd_ready) {
        ++file_generation;
        sd_bytes = bytes;
        if (files_allowed) {
          pikoo::FileService::Key key{};
          if (mount_key(key) && files_allowed &&
              sd_enabled && last == sd_request.load()) {
            files = std::make_unique<pikoo::FileService>("/sdcard/PIKOO", key, available);
            files_ready = files->begin();
#if PIKOO_MOMENTS
            if (files_ready && files_allowed) {
              const auto verified=uncertain.check(board::sd_card_hint(),*files);
              if (verified==pikoo::PhotoCheck::Verified && available()) {
                ++snapshot_stats.verified;
                history.note(now(),"snapshot_verified");
              } else if (verified==pikoo::PhotoCheck::Missing) {
                history.note(now(),"snapshot_unverified");
              }
            }
#endif
            metadata_names = files->names();
            last_file_error = files->error();
          } else {
            last_file_error = "media_key";
            failed = true; // remount on the next access, never replay a write
          }
          mbedtls_platform_zeroize(key.data(), key.size());
        }
        if (failed || (files && !files_ready && !strcmp(files->error(), "index_io"))) disconnect();
        else sd_free = board::sd_free_bytes();
      }
    }
    sd_completed = last;
    if (!task) {
      signal_session();
      continue;
    }
    auto &job = *task;
    if (files && job.generation == current_card()) {
      owner = job.kind == MediaJob::Work ? job.token : 0;
      switch (job.kind) {
#if PIKOO_MOMENTS
      case MediaJob::Photo: {
        const auto start = now();
        auto &capture = job.capture;
        if (available() && capture.jpeg && capture.serial &&
            capture.card == job.generation && job.token == capture.serial) {
          job.file.kind = pikoo::FileKind::Photo;
          job.file.title = "Pikoo";
          job.file.width = capture.width;
          job.file.height = capture.height;
          job.file.created = capture.captured;
          const auto *data = reinterpret_cast<const char *>(capture.jpeg.get());
          job.ok = files->save(job.file, std::string_view(data, capture.bytes));
          job.failure = job.ok ? "none" : files->error();
        }
        job.write_ms = uint32_t(now() - start);
        break;
      }
#endif
      case MediaJob::Work:
        if (available())
          job.ok = files->save(job.file, job.content);
        break;
      case MediaJob::Works:
      case MediaJob::Album:
      case MediaJob::Usb:
        if (job.maintenance != MediaJob::None) {
          if (muted && !awake)
            job.ok = job.maintenance == MediaJob::Inspect
                         ? files->inspect(job.temporary, job.without_signature)
                         : files->finish(job.offset);
          break;
        }
        job.ok = files->list(job.kind == MediaJob::Album || job.photos,
                             job.offset, job.entries, job.count, job.category);
#if PIKOO_HAS_CAMERA
        if (job.ok && job.kind == MediaJob::Album) {
          if (job.entries.size() > 4)
            job.entries.resize(4);
          for (size_t i = 0; i < job.entries.size() && available(); ++i) {
            auto &e = job.entries[i];
            std::string bytes;
            if (files->read(e, bytes))
              job.tiles[i] = pikoo::camera::thumbnail(bytes, e.width, e.height);
            // Query on this worker through the SQLite queue. No access to
            // mutable session data and no four sequential waits on Live.
            if (job.tiles[i] && family_ready &&
                !pikoo::FamilyStore::lookup_photo(pikoo::run_memory, e.seal,
                                                  e.id)
                     .id.empty())
              job.stars |= 1 << i;
          }
        }
#endif
        break;
      case MediaJob::Delete:
        job.ok = files->erase(job.file);
        break;
      case MediaJob::Read:
      case MediaJob::Open:
        job.ok = files->read(job.file, job.content);
        if (job.ok && job.file.kind == pikoo::FileKind::Photo) {
#if PIKOO_HAS_CAMERA
          job.image = pikoo::camera::album_image(job.content, job.file.width,
                                                 job.file.height);
          job.ok = bool(job.image);
          job.content.clear();
#else
          job.ok = false;
#endif
        }
        break;
      }
      metadata_names = files->names();
      owner = 0;
      if (job.kind != MediaJob::Open && job.kind != MediaJob::Read)
        job.content.clear();
      job.ok =
          job.ok && job.generation == current_card() && present();
      if (!job.ok) present();
#if PIKOO_MOMENTS
      if (job.kind==MediaJob::Photo && !job.ok && job.file.id &&
          (!strcmp(job.failure,"commit_unknown") || !strcmp(job.failure,"none"))) {
        job.failure="commit_unknown";
        ++snapshot_stats.uncertain;
        if (files_allowed) uncertain.remember(board::sd_card_hint(),job.file);
      }
#endif
      if (failed) {
        // Invalidate pending confirmations immediately, including a
        // transient failure during a write. Do not finish on another card.
        job.ok = false;
        files_ready = false;
        ++file_generation;
        if (!retry(board::sd_present)) disconnect();
        else {
          ++sd_request; // rebuild the filesystem on a new generation
        }
      } else sd_free = board::sd_free_bytes();
      last_file_error =
          job.ok ? "none" : (!files || sd_free == 0 ? "full_or_removed" : files->error());
    } else {
      last_file_error = "unavailable";
    }
#if PIKOO_MOMENTS
    job.capture.jpeg.reset(); // the receipt never owns the image
#endif
    std::lock_guard<std::mutex> lock(media_lock);
    media_results.push_back(std::move(job));
    media_pending = true;
    signal_session();
  }
}
#endif
