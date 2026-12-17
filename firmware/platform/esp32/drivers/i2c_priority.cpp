// SPDX-License-Identifier: Apache-2.0
#include "driver/i2c_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "runtime_metrics.hpp"

// On the Audio Board, camera SCCB, keys, touch and codecs share a single
// synchronous I2C bus. IDF 5.5 serializes transfers with a binary semaphore
// (no priority inheritance). Use a mutex per transaction so the current
// owner can finish one register even if AFE preempts the camera. Never lock a whole
// sensor startup, a frame wait or the time between button samples.
namespace {
// Directly retaking a just-released mutex can starve a waiter of the same
// priority or on the other core. Reserve the next turn while waiting for
// ownership, then release the turn before doing the actual I2C transaction.
struct Bus {
  StaticSemaphore_t line{}, wire{};
  SemaphoreHandle_t next = xSemaphoreCreateMutexStatic(&line);
  SemaphoreHandle_t owner = xSemaphoreCreateMutexStatic(&wire);
};

Bus &shared_bus() {
  static Bus bus;
  return bus;
}

template<class Call> esp_err_t transfer(int timeout, Call call) {
  auto &bus = shared_bus();
  const auto start = xTaskGetTickCount();
  const auto ticks = timeout < 0 ? portMAX_DELAY : pdMS_TO_TICKS(timeout);
  const auto expired = [] {
    ++pikoo::runtime::bus_wait_timeouts;
    return ESP_ERR_TIMEOUT;
  };
  if (xSemaphoreTake(bus.next, ticks) != pdTRUE) return expired();
  const TickType_t waited = xTaskGetTickCount() - start;
  const bool granted = timeout < 0 ? xSemaphoreTake(bus.owner, portMAX_DELAY) == pdTRUE
      : (waited < ticks || !timeout) &&
        xSemaphoreTake(bus.owner, timeout ? ticks - waited : 0) == pdTRUE;
  xSemaphoreGive(bus.next);
  if (!granted) return expired();
  const TickType_t elapsed = xTaskGetTickCount() - start;
  // Charge the wait against the original deadline. Preserve poll / forever.
  if (timeout > 0 && elapsed >= ticks) {
    xSemaphoreGive(bus.owner);
    return expired();
  }
  const auto result = call(timeout > 0 ? timeout - int(pdTICKS_TO_MS(elapsed)) : timeout);
  xSemaphoreGive(bus.owner);
  if (result == ESP_ERR_TIMEOUT) ++pikoo::runtime::bus_driver_timeouts;
  return result;
}
} // namespace

extern "C" {
decltype(i2c_master_transmit) __real_i2c_master_transmit;
decltype(i2c_master_transmit_receive) __real_i2c_master_transmit_receive;
decltype(i2c_master_receive) __real_i2c_master_receive;
decltype(i2c_master_probe) __real_i2c_master_probe;

esp_err_t __wrap_i2c_master_transmit(i2c_master_dev_handle_t d, const uint8_t *p, size_t n, int ms) {
  return transfer(ms, [&](int left) { return __real_i2c_master_transmit(d, p, n, left); });
}
esp_err_t __wrap_i2c_master_transmit_receive(i2c_master_dev_handle_t d, const uint8_t *p,
                                            size_t n, uint8_t *out, size_t len, int ms) {
  return transfer(ms, [&](int left) {
    return __real_i2c_master_transmit_receive(d, p, n, out, len, left);
  });
}
esp_err_t __wrap_i2c_master_receive(i2c_master_dev_handle_t d, uint8_t *p, size_t n, int ms) {
  return transfer(ms, [&](int left) { return __real_i2c_master_receive(d, p, n, left); });
}
esp_err_t __wrap_i2c_master_probe(i2c_master_bus_handle_t b, uint16_t address, int ms) {
  return transfer(ms, [&](int left) { return __real_i2c_master_probe(b, address, left); });
}
}
