// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#include "agent_tunnel.hpp"
#include "pikoo_agent.hpp"

#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_transport_internal.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "lwip/tcp.h"
#include "mbedtls/net_sockets.h"
#include "mbedtls/platform_util.h"
#include "mbedtls/ssl.h"
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <limits>
#include <mutex>
#include <new>
#include <utility>

namespace pikoo {
namespace {
constexpr int Invalid = -1;
constexpr int MaxWaitMs = 15000;

int remaining(int64_t deadline) {
  return int(std::clamp<int64_t>((deadline - esp_timer_get_time() + 999) / 1000,
                                 0, std::numeric_limits<int>::max()));
}

struct Layer {
  mbedtls_ssl_context ssl;
  mbedtls_ssl_config config;
  Layer() {
    mbedtls_ssl_init(&ssl);
    mbedtls_ssl_config_init(&config);
  }
  ~Layer() { free(); }
  void free() {
    mbedtls_ssl_free(&ssl);
    mbedtls_ssl_config_free(&config);
  }
  bool init(const char *name) {
    if (mbedtls_ssl_config_defaults(&config, MBEDTLS_SSL_IS_CLIENT,
                                    MBEDTLS_SSL_TRANSPORT_STREAM,
                                    MBEDTLS_SSL_PRESET_DEFAULT))
      return false;
    mbedtls_ssl_conf_rng(
        &config,
        [](void *, unsigned char *buf, size_t size) {
          esp_fill_random(buf, size);
          return 0;
        },
        nullptr);
    mbedtls_ssl_conf_authmode(&config, MBEDTLS_SSL_VERIFY_REQUIRED);
    return esp_crt_bundle_attach(&config) == ESP_OK &&
           !mbedtls_ssl_setup(&ssl, &config) &&
           !mbedtls_ssl_set_hostname(&ssl, name);
  }
};

struct Tunnel {
  runtime::Network *metrics = &runtime::live_net;
  std::string host;
  std::string basic;
  uint16_t port;
  std::atomic<int> fd{Invalid};
  std::atomic<int> status{0};
  std::atomic<bool> aborted{false};
  // Only the Audio Board Live connection sets this before starting the
  // WebSocket client. Stop overriding the normal timeouts on HTTP upgrade.
  std::atomic<int64_t> setup_us{0};
  int64_t deadline_us(int timeout, int minimum = 0, int ceiling = MaxWaitMs) const {
    const auto setup = setup_us.load();
    return setup ? setup : esp_timer_get_time() +
                               int64_t(std::clamp(timeout, minimum, ceiling)) * 1000;
  }
  std::mutex io;
  const TransportAccess access;
  // FreeRTOS keeps an inherited priority until the last held mutex is
  // released. A single-owner HTTP worker must not keep a borrowed priority
  // for a whole TLS operation. Socket abort still uses socket_mutex.
  std::unique_lock<std::mutex> lock_io() {
    std::unique_lock<std::mutex> lock(io, std::defer_lock);
    if (access == TransportAccess::Shared) lock.lock();
    return lock;
  }
  std::mutex socket_mutex;
  Layer proxy, upstream;
  ConnectionFault fault{};
  bool fail(const char *where, int code, const char *reason) {
    std::lock_guard<std::mutex> lock(socket_mutex);
    fault = {where, code, reason};
    return false;
  }

  bool proxied;
#if PIKOO_LIVE_VIDEO
  bool check_upgrade = false;
  bool ice = false;
#endif
  Tunnel(const NetworkConfig &network,
         TransportAccess use = TransportAccess::Shared)
      : basic(network.proxy_basic), port(443), access(use),
        proxied(!network.proxy_url.empty()) {
    if (proxied) {
      auto e = endpoint(network.proxy_url, "https");
      host = e.host;
      port = e.port;
    }
  }
  ~Tunnel() {
    close_socket();
    mbedtls_platform_zeroize(basic.data(), basic.size());
  }
  int wait(bool write, int timeout) const {
    const int socket = fd.load();
    if (socket < 0 || socket >= FD_SETSIZE || aborted)
      return -1;
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(socket, &fds);
    timeval tv{timeout / 1000, (timeout % 1000) * 1000};
    return select(socket + 1, write ? nullptr : &fds, write ? &fds : nullptr,
                  nullptr, &tv);
  }
  void close_socket() {
    std::lock_guard<std::mutex> lock(socket_mutex);
    const int socket = fd.exchange(Invalid);
    if (socket != Invalid)
      ::close(socket);
  }
  void abort() {
    std::lock_guard<std::mutex> lock(socket_mutex);
    aborted = true;
    const int socket = fd.load();
    if (socket != Invalid)
      shutdown(socket, SHUT_RDWR);
  }
  bool tcp(int64_t deadline) {
    addrinfo hints{}, *list = nullptr;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    const auto lookup = esp_timer_get_time();
    int rc = getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &list);
    const auto resolved = esp_timer_get_time();
    metrics->dns.record(resolved - lookup);
    if (rc)
      return fail("resolve", rc, "dns_error");
    int last_error = 0;
    bool connected = false;
    for (auto addr = list; addr && !aborted && remaining(deadline);
         addr = addr->ai_next) {
      const int socket =
          ::socket(addr->ai_family, addr->ai_socktype, addr->ai_protocol);
      if (socket < 0) {
        last_error = errno;
        continue;
      }
      {
        std::lock_guard<std::mutex> lock(socket_mutex);
        fd = socket;
      }
      int enabled = 1;
      setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, &enabled, sizeof(enabled));
      if (!aborted && fcntl(socket, F_SETFL, O_NONBLOCK) == 0 &&
          (::connect(socket, addr->ai_addr, addr->ai_addrlen) == 0 ||
           (errno == EINPROGRESS && wait(true, remaining(deadline)) > 0))) {
        int error = 0;
        socklen_t length = sizeof(error);
        if (getsockopt(socket, SOL_SOCKET, SO_ERROR, &error, &length) != 0)
          error = errno;
        last_error = error;
        connected = error == 0;
      } else {
        last_error = errno;
      }
      if (connected)
        break;
      close_socket();
    }
    metrics->tcp.record(esp_timer_get_time() - resolved);
    freeaddrinfo(list);
    return connected || fail("tcp_connect", remaining(deadline) ? last_error : ETIMEDOUT, "tcp_error");
  }

  template <typename Operation>
  int perform(int64_t deadline, Operation op, bool retry = true,
              int *wait_error = nullptr) {
    while (!aborted) {
      int result;
      {
        auto lock = lock_io();
        result = op();
      }
      if (result != MBEDTLS_ERR_SSL_WANT_READ &&
          result != MBEDTLS_ERR_SSL_WANT_WRITE)
        return result;
      const int timeout = remaining(deadline);
      if (!retry || !timeout)
        return 0;
      const int ready = wait(result == MBEDTLS_ERR_SSL_WANT_WRITE, timeout);
      if (ready < 0 && wait_error)
        *wait_error = errno;
      if (ready <= 0)
        return ready;
    }
    return -1;
  }

  bool handshake(Layer &layer, int64_t deadline) {
    bool complete = false;
    int wait_error = 0;
    const int result = perform(deadline, [&] {
      const int error = mbedtls_ssl_handshake(&layer.ssl);
      complete = !error;
      return error;
    }, true, &wait_error);
    if (wait_error)
      return fail(&layer == &proxy ? "proxy_wait" : "service_wait",
                  wait_error, "socket_error");
    const char *phase = &layer == &proxy ? "proxy_tls" : "service_tls";
    if (result == MBEDTLS_ERR_SSL_CONN_EOF ||
        result == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY ||
        result == MBEDTLS_ERR_NET_CONN_RESET)
      return fail(phase, result, "tls_peer_closed");
    if (result == MBEDTLS_ERR_NET_RECV_FAILED || result == MBEDTLS_ERR_NET_SEND_FAILED)
      return fail(phase, result, "socket_error");
    if (result == MBEDTLS_ERR_SSL_TIMEOUT)
      return fail(phase, result, "tls_timeout");
    if (result || !complete)
      return fail(phase, result, result ? "tls_error" : "tls_timeout");
    const auto flags = mbedtls_ssl_get_verify_result(&layer.ssl);
    return !flags || fail(phase, int(flags), "tls_error");
  }

  static int raw_send(void *context, const unsigned char *bytes, size_t size) {
    auto count = ::send(static_cast<Tunnel *>(context)->fd, bytes, size, 0);
    return count >= 0 ? count
           : (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
               ? MBEDTLS_ERR_SSL_WANT_WRITE
               : MBEDTLS_ERR_NET_SEND_FAILED;
  }
  static int raw_read(void *context, unsigned char *bytes, size_t size) {
    auto count = ::recv(static_cast<Tunnel *>(context)->fd, bytes, size, 0);
    return count >= 0 ? count
           : (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
               ? MBEDTLS_ERR_SSL_WANT_READ
               : MBEDTLS_ERR_NET_RECV_FAILED;
  }
  bool connect(const char *destination, uint16_t destination_port,
               int timeout) {
    const int ceiling = proxied && access == TransportAccess::Exclusive
                            ? BackgroundConnectMs : MaxWaitMs;
    const int64_t deadline = deadline_us(timeout, 1, ceiling);
    const auto started = esp_timer_get_time();
    {
      std::lock_guard<std::mutex> lock(socket_mutex);
      fault = {};
      status = 0;
    }
    if (!proxied) {
      host = destination;
      port = destination_port;
    }
    if (!tcp(deadline))
      return false;
    const auto tcp_ready = esp_timer_get_time();
    auto proxy_ready = tcp_ready, tunnel_ready = tcp_ready;
    if (proxied) {
      if (!proxy.init(host.c_str()))
        return fail("proxy_init", 0, "tls_init");
      mbedtls_ssl_set_bio(&proxy.ssl, this, raw_send, raw_read, nullptr);
      const bool secure = handshake(proxy, deadline);
      proxy_ready = esp_timer_get_time();
      metrics->proxy_tls.record(proxy_ready - tcp_ready);
      if (!secure) return false;
      std::string request;
#if PIKOO_LIVE_VIDEO
      if (check_upgrade) {
        const auto authority = (host.find(':') == std::string::npos ? host :
                                 "[" + host + "]") + ":" + std::to_string(port);
        request = "GET https://" + authority +
                  "/.well-known/masque/udp/api.openai.com/443/ HTTP/1.1\r\nHost: " +
                  authority + "\r\nConnection: Upgrade\r\nUpgrade: connect-udp\r\n"
                  "Capsule-Protocol: ?1\r\n";
        if (!basic.empty()) request += "Proxy-Authorization: Basic " + basic + "\r\n";
        request += "\r\n";
      } else
#endif
        request = connect_request(destination, destination_port, basic);
      size_t sent = 0;
      int n = 0;
      while (sent < request.size()) {
        n = perform(deadline, [&] {
          return mbedtls_ssl_write(
              &proxy.ssl,
              reinterpret_cast<const unsigned char *>(request.data() + sent),
              request.size() - sent);
        });
        if (n <= 0)
          break;
        sent += n;
      }
      mbedtls_platform_zeroize(request.data(), request.size());
      if (!sent || sent != request.size())
        return fail("proxy_write", n, "proxy_error");
      std::string headers;
      while (headers.size() < 8192 &&
             (headers.size() < 4 ||
              headers.substr(headers.size() - 4) != "\r\n\r\n")) {
        unsigned char byte;
        n = perform(deadline, [&] {
          return mbedtls_ssl_read(&proxy.ssl, &byte, 1);
        });
        if (n != 1)
          return fail("proxy_read", n, "proxy_error");
        headers.push_back(char(byte));
      }
      status = connect_status(headers);
#if PIKOO_LIVE_VIDEO
      if (check_upgrade) return false; // Only measure. Never send media here.
#endif
      if (status != 200)
        return fail("proxy_response", status, "proxy_error");
#if PIKOO_LIVE_VIDEO
      if (ice) return true;
#endif
      tunnel_ready = esp_timer_get_time();
      metrics->tunnel.record(tunnel_ready - proxy_ready);
    }
    if (!upstream.init(destination))
      return fail("service_init", 0, "tls_init");
    if (proxied)
      mbedtls_ssl_set_bio(
          &upstream.ssl, this,
          [](void *p, const unsigned char *b, size_t n) {
            return mbedtls_ssl_write(&static_cast<Tunnel *>(p)->proxy.ssl, b,
                                     n);
          },
          [](void *p, unsigned char *b, size_t n) {
            return mbedtls_ssl_read(&static_cast<Tunnel *>(p)->proxy.ssl, b, n);
          },
          nullptr);
    else
      mbedtls_ssl_set_bio(&upstream.ssl, this, raw_send, raw_read, nullptr);
    const bool established = handshake(upstream, deadline);
    metrics->service_tls.record(esp_timer_get_time() - tunnel_ready);
    if (!established)
      return false;
    ESP_LOGI("pikoo",
             "service_tls proxied=%d tcp_ms=%lld proxy_tls_ms=%lld "
             "connect_ms=%lld service_tls_ms=%lld internal_min=%u largest=%u",
             int(proxied), (tcp_ready - started) / 1000,
             (proxy_ready - tcp_ready) / 1000,
             (tunnel_ready - proxy_ready) / 1000,
             (esp_timer_get_time() - tunnel_ready) / 1000,
             unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)),
             unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)));
    return true;
  }

  int poll(int timeout) {
    {
      auto lock = lock_io();
      if (mbedtls_ssl_check_pending(&upstream.ssl) ||
          mbedtls_ssl_check_pending(&proxy.ssl))
        return 1;
    }
    return wait(false, std::clamp(timeout, 0, MaxWaitMs));
  }
  mbedtls_ssl_context *stream() {
#if PIKOO_LIVE_VIDEO
    if (ice) return &proxy.ssl;
#endif
    return &upstream.ssl;
  }
};

Tunnel &context(esp_transport_handle_t t) {
  return *static_cast<Tunnel *>(esp_transport_get_context_data(t));
}
} // namespace

#if PIKOO_LIVE_VIDEO
int udp_upgrade_status(const NetworkConfig &network) {
  const auto endpoint_info = endpoint(network.proxy_url, "https");
  if (!endpoint_info.valid || endpoint_info.path != "/" ||
      (!network.proxy_basic.empty() && !safe_header(network.proxy_basic)))
    return -1;
  Tunnel proxy_only(network);
  proxy_only.check_upgrade = true;
  proxy_only.connect("api.openai.com", 443, 5000);
  return proxy_only.status;
}

esp_transport_handle_t ice_tunnel(const NetworkConfig &network) {
  if (network.proxy_url.empty()) return nullptr;
  auto t = service_transport(network);
  if (t) context(t).ice = true;
  return t;
}
#endif

void measure_transport(esp_transport_handle_t t, runtime::Network &metrics) {
  context(t).metrics = &metrics;
}

esp_transport_handle_t service_transport(const NetworkConfig &network,
                                         TransportAccess access) {
  if ((!network.proxy_url.empty() &&
       !endpoint(network.proxy_url, "https").valid) ||
      (!network.proxy_basic.empty() && !safe_header(network.proxy_basic)))
    return nullptr;
  auto state = new (std::nothrow) Tunnel(network, access);
  if (!state)
    return nullptr;
  auto t = esp_transport_init();
  if (!t) {
    delete state;
    return nullptr;
  }
  esp_transport_set_context_data(t, state);
  esp_transport_set_func(
      t,
      [](esp_transport_handle_t handle, const char *host, int port,
         int timeout) {
        auto &s = context(handle);
        return host && port > 0 && port <= 65535 &&
                       s.connect(host, uint16_t(port), timeout)
                   ? 0
                   : -1;
      },
      [](esp_transport_handle_t handle, char *out, int size, int timeout) {
        auto &s = context(handle);
        bool eof = false;
        const auto result = s.perform(
            s.deadline_us(timeout),
            [&] {
              const auto count = mbedtls_ssl_read(
                  s.stream(), reinterpret_cast<unsigned char *>(out),
                  size);
              eof = count == 0 || count == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY;
              return count;
            });
#if PIKOO_LIVE_VIDEO
        if (s.ice && (eof || result<0))
          printf("PIKOO_VIDEO tunnel_eof=%d tls_read=%d\n",int(eof),result);
#endif
        if (eof) return int(ERR_TCP_TRANSPORT_CONNECTION_CLOSED_BY_FIN);
        // select() and local abort also return -1. ESP-IDF reserves that
        // value for FIN. Never accept an interrupted close-delimited HTTP
        // body as complete or report a local socket failure as peer EOF.
        return result == ERR_TCP_TRANSPORT_CONNECTION_CLOSED_BY_FIN
            ? int(ERR_TCP_TRANSPORT_CONNECTION_FAILED) : result;
      },
      [](esp_transport_handle_t handle, const char *data, int size,
         int timeout) {
        auto &s = context(handle);
        return s.perform(s.deadline_us(timeout),
                         [&] {
                           return mbedtls_ssl_write(
                               s.stream(),
                               reinterpret_cast<const unsigned char *>(data),
                               size);
                         });
      },
      [](esp_transport_handle_t handle) {
        context(handle).close_socket();
        return 0;
      },
      [](esp_transport_handle_t handle, int timeout) {
        return context(handle).poll(timeout);
      },
      [](esp_transport_handle_t handle, int timeout) {
        return context(handle).wait(true, std::clamp(timeout, 0, MaxWaitMs));
      },
      [](esp_transport_handle_t handle) {
        delete &context(handle);
        return 0;
      });
  // The pinned IDF WebSocket close handler polls this socket after a peer
  // close.
  t->_get_socket = [](esp_transport_handle_t handle) {
    return context(handle).fd.load();
  };
  esp_transport_set_parent_transport_func(
      t, [](esp_transport_handle_t handle) { return handle; });
  esp_transport_set_default_port(t, 443);
  return t;
}

void set_setup_deadline(esp_transport_handle_t t, uint64_t deadline_ms) {
  if (t)
    context(t).setup_us = int64_t(deadline_ms) * 1000;
}

ConnectionFault tunnel_fault(esp_transport_handle_t t) {
  if (!t)
    return {};
  auto &s = context(t);
  std::lock_guard<std::mutex> lock(s.socket_mutex);
  return s.fault;
}

int tunnel_status(esp_transport_handle_t t) {
  return t ? context(t).status.load() : 0;
}
void abort_tunnel(esp_transport_handle_t t) {
  if (t)
    context(t).abort();
}
} // namespace pikoo
