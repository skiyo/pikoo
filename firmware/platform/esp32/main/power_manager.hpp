// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <atomic>
#include <cstdio>
#include <cstdint>
#include "sdkconfig.h"
#include "esp_pm.h"
#include "esp_private/esp_clk.h"
#include "esp_timer.h"
#include "esp_attr.h"
#include "driver/usb_serial_jtag.h"

// The session task owns the foreground lease. Workers take independent
// leases so a cancelled request can finish draining after the UI exits.
class PowerManager {
 public:
  enum Resource : unsigned {
    Live = 1, Camera = 2, Vision = 4, Library = 8, Network = 16,
    Audio = 32, Wake = 64, Display = 128, Sd = 256, Database = 512,
    Backend = 1024, Usb = 2048, Boot = 4096, Sensor = 8192
  };
  void begin() {
#if PIKOO_CAMERA_COMPANION && CONFIG_PM_ENABLE
    if (esp_pm_lock_create(ESP_PM_CPU_FREQ_MAX, 0, "pikoo", &fast_) != ESP_OK ||
        esp_pm_lock_create(ESP_PM_NO_LIGHT_SLEEP, 0, "pikoo_io", &awake_) != ESP_OK)
      return;
    ready_ = true;
    acquire(Boot);
#if CONFIG_PM_LIGHT_SLEEP_CALLBACKS
    esp_pm_sleep_cbs_register_config_t callbacks{};
    callbacks.exit_cb = after_sleep;
    callbacks.exit_cb_user_arg = this;
    meter_ = esp_pm_light_sleep_register_cbs(&callbacks) == ESP_OK;
#endif
    esp_pm_config_t cfg{};
    cfg.max_freq_mhz = 240;
    cfg.min_freq_mhz = 40;
    cfg.light_sleep_enable = true;
    enabled_ = esp_pm_configure(&cfg) == ESP_OK;
#endif
  }
  // Foreground reasons share one reference, not one per screen update.
  bool foreground(unsigned next) {
    const auto old = foreground_.load();
    if (old == next) return false;
    if (old == 0 && next) lock();
    foreground_ = next;
    if (old == Boot) {
      workers_.fetch_and(~unsigned(Boot));
      if (!next) unlock();
    }
    else if (old && !next) unlock();
    return (old == 0) != (next == 0);
  }
  bool idle() const { return !(foreground_.load() & ~unsigned(Wake)); }
  unsigned reasons() const { return foreground_.load() | workers_.load(); }
  void acquire(Resource r) {
    lock();
    workers_.fetch_or(r);
  }
  void release(Resource r) {
    workers_.fetch_and(~unsigned(r));
    unlock();
  }
  struct Lease {
    PowerManager &owner;
    Resource resource;
    Lease(PowerManager &manager, Resource kind) : owner(manager), resource(kind) {
      owner.acquire(resource);
    }
    ~Lease() { owner.release(resource); }
    Lease(const Lease &) = delete;
    Lease &operator=(const Lease &) = delete;
  };
  bool enabled() const { return enabled_; }
  std::atomic<uint32_t> failures{0};
  void report(bool stats) const {
    const auto usec = uint64_t(esp_timer_get_time());
    const auto slept = uint64_t(sleep_ms_.load());
    const unsigned mask = reasons();
    printf("PIKOO_POWER {\"query\":\"%s\",\"state\":\"%s\",\"pm\":%d,"
           "\"cpu_mhz\":%u,\"usb_host\":%d,\"blockers\":%u,\"locks\":%u,"
           "\"meter\":%d,\"sleep_count\":%u,\"sleep_ms\":%llu,"
           "\"awake_ms\":%llu,\"recovery_errors\":%u}\n",
           stats ? "stats" : "status", mask ? "busy" : "standby", int(enabled_),
           unsigned(esp_clk_cpu_freq()/1000000), int(usb_serial_jtag_is_connected()),
           mask, unsigned(locks_.load()), int(meter_), unsigned(sleeps_.load()),
           (unsigned long long)slept,
           (unsigned long long)(usec/1000 > slept ? usec/1000 - slept : 0),
           unsigned(failures.load()));
  }
 private:
  void lock() {
#if PIKOO_CAMERA_COMPANION && CONFIG_PM_ENABLE
    if (!ready_) return;
    esp_pm_lock_acquire(awake_);
    esp_pm_lock_acquire(fast_);
    ++locks_;
#endif
  }
  void unlock() {
#if PIKOO_CAMERA_COMPANION && CONFIG_PM_ENABLE
    if (!ready_) return;
    --locks_;
    esp_pm_lock_release(fast_);
    esp_pm_lock_release(awake_);
#endif
  }
#if PIKOO_CAMERA_COMPANION && CONFIG_PM_LIGHT_SLEEP_CALLBACKS
  // IDF calls this under its idle critical section. No allocations, locks,
  // serial output or 64-bit atomics are safe here.
  static esp_err_t after_sleep(int64_t us, void *arg);
#endif
  std::atomic<unsigned> foreground_{Boot}, workers_{0}, locks_{0};
  std::atomic<uint32_t> sleeps_{0}, sleep_ms_{0};
  [[maybe_unused]] uint32_t remainder_ = 0;
  [[maybe_unused]] esp_pm_lock_handle_t fast_ = nullptr, awake_ = nullptr;
  [[maybe_unused]] bool ready_ = false;
  bool enabled_ = false, meter_ = false;
};
inline PowerManager power;
