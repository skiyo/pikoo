// SPDX-License-Identifier: Apache-2.0
#include "runtime_metrics.hpp"
#include "storage_progress.hpp"
#include "esp_timer.h"
#include "agent_storage.hpp"
#include "power_manager.hpp"
#include "esp_partition.h"
#include "esp_sqlite3.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "wear_levelling.h"
#include "wl_pages.hpp"
#include <algorithm>
#include <atomic>
#include <memory>

// The memory volume is the only WL device. Wrap the FatFS calls before
// the first mount, including journal recovery. Leave erase and sync intact.
extern "C" esp_err_t __real_wl_read(wl_handle_t, size_t, void *, size_t);
extern "C" esp_err_t __real_wl_write(wl_handle_t, size_t, const void *, size_t);

template <typename Buffer, typename Transfer>
static esp_err_t flash_transfer(wl_handle_t handle, size_t address, Buffer data,
                                size_t length, Transfer transfer) {
  if (!data)
    return ESP_ERR_INVALID_ARG;
  const auto capacity = wl_size(handle);
  if (!capacity || address > capacity || length > capacity - address)
    return ESP_ERR_INVALID_SIZE;
  return pikoo::transfer_wl_pages(
      address, length, [&](size_t at, size_t offset, size_t count) {
        return transfer(handle, at, data + offset, count);
      });
}

extern "C" esp_err_t __wrap_wl_read(wl_handle_t handle, size_t address,
                                    void *data, size_t length) {
  return flash_transfer(handle, address, static_cast<unsigned char *>(data),
                        length, __real_wl_read);
}
extern "C" esp_err_t __wrap_wl_write(wl_handle_t handle, size_t address,
                                     const void *data, size_t length) {
  return flash_transfer(handle, address, static_cast<const unsigned char *>(data),
                        length, __real_wl_write);
}

namespace pikoo {
namespace {
QueueHandle_t jobs = nullptr;
std::atomic<bool> healthy{false}, dirty{false};
std::atomic<TaskHandle_t> idle_owner{nullptr};
struct Job {
  std::atomic<int> owners{2};
  SemaphoreHandle_t done = xSemaphoreCreateBinary();
  TaskHandle_t notify = nullptr;
  bool ok = false, boot = false;
  std::function<void(MemoryStore)> execute;
  StoreOp op;
  explicit Job(StoreOp &&o) : op(std::move(o)) {}
  ~Job() {
    if (done)
      vSemaphoreDelete(done);
  }
  void release() {
    if (--owners == 0)
      delete this;
  }
};
bool blank(const esp_partition_t *part) {
  unsigned char b[512];
  for (size_t start = 0; start < part->size; start += sizeof(b))
    if (esp_partition_read(part, start, b, sizeof b) != ESP_OK ||
        !std::all_of(std::begin(b), std::end(b),
                     [](auto c) { return c == 255; }))
      return false;
  return true;
}
const esp_partition_t *memory_partition() {
  auto part = esp_partition_find_first(
      ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_FAT, "agent_memory");
  return part && part->address == 0xA70000 && part->size == 0x200000 &&
                 part->erase_size == FlashPage
             ? part
             : nullptr;
}
bool mount(SqlMemory &db) {
  auto part = memory_partition();
  if (!part)
    return false;
  // Independent marker survives a corrupt FAT volume. Only an erased,
  // never-commissioned partition or its own interrupted initialization
  // can enter the creation path. The old two slots remain read-only.
  nvs_handle_t h;
  if (nvs_flash_init_partition("agent_secret") != ESP_OK ||
      nvs_open_from_partition("agent_secret", "memory_layout", NVS_READWRITE,
                              &h) != ESP_OK)
    return false;
  struct Close {
    nvs_handle_t h;
    ~Close() { nvs_close(h); }
  } close{h};
  uint8_t state = 0;
  auto err = nvs_get_u8(h, "schema", &state);
  if (err == ESP_ERR_NVS_NOT_FOUND) {
    if (!blank(part) || nvs_set_u8(h, "schema", 1) != ESP_OK ||
        nvs_commit(h) != ESP_OK)
      return false;
    state = 1;
  } else if (err != ESP_OK || (state != 1 && state != 3))
    return false;
  std::string source;
  if (state == 1 && !legacy_for_migration(source))
    return false;
  esp_vfs_fat_mount_config_t cfg{};
  cfg.max_files = 5;
  cfg.format_if_mount_failed = state == 1;
  cfg.allocation_unit_size = 4096;
  static wl_handle_t wl = WL_INVALID_HANDLE;
  if (esp_vfs_fat_spiflash_mount_rw_wl("/memory", "agent_memory", &cfg, &wl) !=
          ESP_OK ||
      esp_sqlite3_init() != ESP_OK ||
      !db.open("/memory/agent.db", state == 1, source))
    return false;
  return state == 3 ||
         (nvs_set_u8(h, "schema", 3) == ESP_OK && nvs_commit(h) == ESP_OK);
}
void worker(void *) {
  runtime::sqlite_task=xTaskGetCurrentTaskHandle();
  SqlMemory db;
  DrainRetry retry;
  for (;;) {
    Job *job = nullptr;
    if (xQueueReceive(jobs, &job, portMAX_DELAY) != pdTRUE)
      continue;
    PowerManager::Lease lease(power, PowerManager::Database);
    if (!job) {
      // An input, capture or new session can preempt a queued idle turn.
      if (!runtime::maintenance_allowed) {
        dirty = true;
        if (auto owner = idle_owner.load()) xTaskNotifyGive(owner);
        continue;
      }
      if (healthy) {
        StoreOp q(db.pending() ? StoreOp::Drain : StoreOp::Compact);
        const auto start = esp_timer_get_time();
        const bool ok = db.run(q);
        if (!ok) ++runtime::failed;
        ++runtime::storage_progress;
        if (q.mode==StoreOp::Drain) {
          runtime::write_us.record(esp_timer_get_time()-start);
          const auto error = db.drain_failure();
          runtime::drain_failure = unsigned(error);
          runtime::drain_at = retry.after(error,esp_timer_get_time()/1000);
          if (error == DrainFailure::Uncertain) healthy = false;
          if (runtime::drain_at) ++runtime::drain_retries;
          if (db.pending() && (ok || runtime::drain_at)) {
            dirty = true;
            if (auto owner = idle_owner.load()) xTaskNotifyGive(owner);
          }
        }
        runtime::drafts = db.pending();
      }
      continue;
    }
    if (job->boot)
      job->ok = mount(db);
    else {
      auto execute = [&](StoreOp &op) {
        const auto began = esp_timer_get_time();
        bool ok = healthy && db.run(op);
        const auto elapsed = esp_timer_get_time() - began;
        runtime::storage_us.record(elapsed);
        (op.mode == StoreOp::Apply ? runtime::write_us : runtime::read_us).record(elapsed);
        if (!ok) ++runtime::failed;
        if (ok && op.mode == StoreOp::Apply) {
          if (!db.pending()) {
            retry = {};
            runtime::drain_at = runtime::drain_failure = 0;
          }
          // A new explicit change can release capacity. A new automatic
          // draft alone must not restart an exhausted retry loop.
          if (!op.staged || !runtime::drain_failure) dirty = true;
        }
        runtime::drafts = db.pending();
        if (ok && op.mode == StoreOp::Restore) healthy = false;
        return ok;
      };
      const auto priority = uxTaskPriorityGet(nullptr);
      if (job->notify) vTaskPrioritySet(nullptr, 1);
      if (job->execute) job->execute(healthy ? MemoryStore(execute) : MemoryStore{});
      else job->ok = execute(job->op);
      if (job->notify) vTaskPrioritySet(nullptr, priority);
    }
    ++runtime::storage_progress;
    xSemaphoreGive(job->done);
    if (job->notify)
      xTaskNotifyGive(job->notify);
    job->release();
  }
}
bool dispatch(StoreOp &op, bool boot) {
  if (!jobs || (!healthy && !boot))
    return false;
  bool maintenance = boot || op.mode == StoreOp::Restore ||
                     op.mode == StoreOp::Export || op.mode == StoreOp::Check;
  const bool mutation =
      boot || op.mode == StoreOp::Apply || op.mode == StoreOp::Restore;
  auto *job = new (std::nothrow) Job(std::move(op));
  if (!job)
    return false;
  job->boot = boot;
  if (!job->done || xQueueSend(jobs, &job, 0) != pdTRUE) {
    delete job;
    return false;
  }
  // FULL-sync commits touch the rollback journal and multiple FAT sectors.
  // A read-sized deadline can expire after a durable commit has started.
  const uint32_t wait_ms = maintenance ? 60000 : (mutation ? 15000 : 1500);
  bool ready = xSemaphoreTake(job->done, pdMS_TO_TICKS(wait_ms)) == pdTRUE;
  bool ok = ready && job->ok;
  if (ready)
    op = std::move(job->op);
  else if (mutation) {
    op.uncertain = true;
    healthy = false; // Do not reuse stale RAM while the worker owns this job.
  }
  job->release();
  return ok;
}
} // namespace

// One asynchronous transaction at a time. Ownership remains shared with
// the database worker until the session consumes the durable receipt.
static Job *photo_job = nullptr;
bool queue_photo_memory(StoreOp &&op) {
  if (photo_job || !healthy || !jobs)
    return false;
  auto job = new (std::nothrow) Job(std::move(op));
  if (!job)
    return false;
  job->notify = xTaskGetCurrentTaskHandle();
  if (!job->done || xQueueSend(jobs, &job, 0) != pdTRUE) {
    delete job;
    return false;
  }
  runtime::photo_started = esp_timer_get_time()/1000;
  photo_job = job;
  return true;
}
bool poll_photo_memory(bool &ok) {
  if (!photo_job || xSemaphoreTake(photo_job->done, 0) != pdTRUE)
    return false;
  runtime::photo_started = 0;
  ok = photo_job->ok;
  photo_job->release();
  photo_job = nullptr;
  return true;
}

bool run_memory(StoreOp &op) { return dispatch(op, false); }

#if PIKOO_HAS_SD
// Only SD's mount path waits here. Use the internal stack even if SQLite
// subsequently becomes unhealthy. Neither subsystem depends on the other's
// media. Job owners keep both the callback and completion safe on timeout.
bool mount_flash_io(std::function<bool()> operation) {
  if (!jobs || !operation) return false;
  auto *job = new (std::nothrow) Job(StoreOp(StoreOp::Base));
  if (!job) return false;
  job->execute = [job, operation = std::move(operation)](MemoryStore) {
    job->ok = operation();
  };
  if (!job->done || xQueueSend(jobs, &job, 0) != pdTRUE) {
    delete job;
    return false;
  }
  const bool ok = xSemaphoreTake(job->done, pdMS_TO_TICKS(1500)) == pdTRUE && job->ok;
  job->release();
  return ok;
}
#endif

bool start_memory(FamilyStore &store) {
  // A pre-migration board runs voice-only. Do not allocate an idle SQLite
  // worker and its 14 KiB internal stack when the volume cannot exist.
  if (!memory_partition())
    return false;
  jobs = xQueueCreate(3, sizeof(Job *));
  if (!jobs ||
      xTaskCreate(worker, "sqlite", 14336, nullptr, 3, nullptr) != pdPASS)
    return false;
  StoreOp boot(StoreOp::Base);
  healthy = dispatch(boot, true);
  if (!healthy || !store.attach(run_memory)) return false;
  store.executor([](std::function<void(MemoryStore)> work) {
    auto *job = new (std::nothrow) Job(StoreOp(StoreOp::Base));
    if (!job) return false;
    job->notify = xTaskGetCurrentTaskHandle();
    job->execute = std::move(work);
    if (!job->done || xQueueSendToFront(jobs,&job,0) != pdTRUE) {
      delete job;
      return false;
    }
    job->release();
    return true;
  });
  return true;
}
uint64_t compact_when_idle() {
  if (!healthy || !dirty.load()) return 0;
  const auto due = runtime::drain_at.load();
  if (due > uint64_t(esp_timer_get_time()/1000)) return due;
  if (!dirty.exchange(false)) return 0;
  runtime::drain_at = 0;
  idle_owner = xTaskGetCurrentTaskHandle();
  Job *empty = nullptr;
  if (xQueueSend(jobs, &empty, 0) != pdTRUE) {
    runtime::drain_at = esp_timer_get_time()/1000 + 250;
    dirty = true;
    return runtime::drain_at.load();
  }
  return 0;
}
} // namespace pikoo
