// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_vision.hpp"
#include "esp_transport.h"
#include <atomic>
namespace pikoo {
// A single worker owns the transport, including idle eviction and teardown.
class HttpClient {
public:
  HttpClient() = default;
  HttpClient(const HttpClient &) = delete;
  HttpClient &operator=(const HttpClient &) = delete;
  void allow_image_reuse(bool allowed) { reuse_image_ = allowed; }
  void allow_background_setup(bool allowed) { background_ = allowed; }
  void idle(const std::atomic<uint64_t> &scope);
  void close() { connection.reset(); }
  bool connected() const { return connection.transport != nullptr; }
  // Established connections serving an exchange, excluding idle keep-alives.
  static unsigned active() { return active_.load(); }
  // Percentage of the request body accepted by the local transport.
  // 100 means waiting for the server, never successful recognition.
  using Notify = void (*)(uint64_t token, uint8_t percent);
  HttpResult request(const HttpRequest &, const NetworkConfig &,
                     const std::atomic<uint64_t> &current,
                     const std::atomic<uint64_t> &scope,
                     JpegBody image = {}, Notify progress = nullptr);
private:
  bool background_ = false;
  bool reuse_image_ = false;
  inline static std::atomic<unsigned> active_{0};
  struct Connection {
    esp_transport_handle_t transport = nullptr;
    std::string origin, proxy_url, proxy_basic;
    uint64_t scope = 0, expires = 0;
    void reset();
    ~Connection() { reset(); }
  } connection;
  HttpResult once(const HttpRequest &, const NetworkConfig &,
                  const std::atomic<uint64_t> &current,
                  const std::atomic<uint64_t> &scope, JpegBody, Notify,
                  bool &transient_setup);
};
} // namespace pikoo
