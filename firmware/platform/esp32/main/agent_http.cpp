// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#include "agent_http.hpp"
#include "agent_tunnel.hpp"
#include "esp_log.h"
#include "esp_timer.h"
#include "mbedtls/platform_util.h"
#include "pikoo_http.hpp"
#include <algorithm>
namespace pikoo {
namespace {
runtime::Network &lane(HttpPurpose purpose, bool image) {
  if (image) return runtime::image_net;
  if (purpose == HttpPurpose::LiveTicket) return runtime::ticket_net;
  if (purpose == HttpPurpose::Search) return runtime::search_net;
  return runtime::backend_net;
}
bool setup_interrupted(ConnectionFault fault) {
  const std::string_view reason = fault.reason ? fault.reason : "";
  const std::string_view stage = fault.stage ? fault.stage : "";
  return reason == "tls_peer_closed" || reason == "tls_timeout" ||
         reason == "socket_error" || reason == "tcp_error" ||
         stage == "proxy_write" || stage == "proxy_read";
}
} // namespace
void HttpClient::Connection::reset() {
  if (transport) esp_transport_destroy(transport);
  transport = nullptr;
  origin.clear();
  proxy_url.clear();
  mbedtls_platform_zeroize(proxy_basic.data(), proxy_basic.size());
  proxy_basic.clear();
  scope = expires = 0;
}
void HttpClient::idle(const std::atomic<uint64_t> &current) {
  if (connection.transport &&
      (connection.scope != current ||
       uint64_t(esp_timer_get_time() / 1000) >= connection.expires))
    connection.reset();
}
HttpResult HttpClient::once(const HttpRequest &r, const NetworkConfig &network,
                            const std::atomic<uint64_t> &current,
                            const std::atomic<uint64_t> &scope,
                            JpegBody image, Notify progress, bool &transient_setup) {
  transient_setup = false;
  HttpResult result{r.token, 0, {}};
  if (!r.token || current != r.token) return result;
  auto &metrics = lane(r.purpose, image.data != nullptr);
  const auto started = esp_timer_get_time();
  metrics.begin(!network.proxy_url.empty());
  auto url = endpoint(r.url, "https");
  if (!url.valid) {
    metrics.stage = "url";
    metrics.failed("invalid_url", 0);
    return result;
  }
  auto remaining = [&] {
    auto now = uint64_t(esp_timer_get_time() / 1000);
    return now < r.deadline && current == r.token
               ? int(std::min<uint64_t>(r.deadline - now, 1000))
               : 0;
  };
  auto host =
      url.host.find(':') == std::string::npos ? url.host : "[" + url.host + "]";
  if (url.port != 443)
    host += ":" + std::to_string(url.port);
  idle(scope);
  if (connection.transport &&
      (connection.scope != r.scope || connection.origin != host ||
       connection.proxy_url != network.proxy_url ||
       connection.proxy_basic != network.proxy_basic ||
       esp_transport_poll_read(connection.transport, 0) != 0))
    connection.reset();
  const bool reused = connection.transport;
  ESP_LOGI("pikoo", "backend connection reused=%d", int(reused));
  auto transport = reused ? connection.transport
                          : service_transport(network, TransportAccess::Exclusive);
  if (!transport) {
    metrics.stage = "init";
    metrics.failed("transport_init", 0);
    return result;
  }
#ifdef ESP_PLATFORM
  measure_transport(transport, metrics);
#endif
  if (reused) ++metrics.reused;
  bool reusable = false;
  ConnectionFault setup_fault{};
  const char *stage = "connect";
  int transport_code = 0, header_status = 0;
  const auto body_bytes = r.body.size() + (image.data ? image.extra_bytes() : 0);
  size_t sent_bytes = 0;
  uint8_t reported = 0;
  std::string wire =
      "POST " + url.path + " HTTP/1.1\r\nHost: " + host +
      "\r\nContent-Type: application/json\r\nAccept: "
      "application/json\r\nAccept-Encoding: identity\r\nConnection: "
      "keep-alive\r\n" +
      (r.authorization.empty() ? ""
                               : "Authorization: " + r.authorization + "\r\n") +
      "Content-Length: " + std::to_string(body_bytes) + "\r\n\r\n";
  auto now = uint64_t(esp_timer_get_time() / 1000);
  const int budget = background_ && !image.data && !network.proxy_url.empty()
                         ? BackgroundConnectMs : 15000;
  const int timeout =
      now < r.deadline ? int(std::min<uint64_t>(r.deadline - now, budget)) : 0;
  if (current == r.token && timeout &&
      (reused || (transport_code = esp_transport_connect(
                       transport, url.host.c_str(), url.port, timeout)) == 0)) {
    ++active_;
    stage = "write";
    metrics.stage = stage;
    const auto send = [&](std::string_view part) {
      size_t sent = 0;
      while (sent < part.size()) {
        const int budget = remaining();
        if (!budget)
          return false;
        const int count = esp_transport_write(
            transport, part.data() + sent,
            std::min<size_t>(4096, part.size() - sent), budget);
        if (count < 0) {
          transport_code = count;
          return false;
        }
        // A TLS write may wait for socket readiness while retaining a record.
        // Resume that write with the same pointer and size, without restarting
        // the HTTP request or advancing the cursor on a zero return.
        sent += count;
        sent_bytes += count;
        if (progress && count && body_bytes && sent_bytes > wire.size()) {
          const auto written = sent_bytes - wire.size();
          const auto percent = uint8_t(100 * written / body_bytes);
          if (percent > reported && written < body_bytes) {
            reported = percent;
            progress(r.token, percent);
          }
        }
      }
      return true;
    };
    const auto write_start = esp_timer_get_time();
    if (progress) progress(r.token, 0);
    if (send(wire) && send(r.body) && (!image.data || image.write(send))) {
      const auto sent = esp_timer_get_time();
      metrics.send.record(sent - write_start);
      bool first = true;
      uint32_t parse_us = 0;
      if (progress) progress(r.token, 100);
      stage = "read";
      metrics.stage = stage;
      HttpResponse response;
      char buffer[2048];
      bool valid = true;
      while (!response.done() && remaining()) {
        int count =
            esp_transport_read(transport, buffer, sizeof(buffer), remaining());
        if (count == ERR_TCP_TRANSPORT_CONNECTION_CLOSED_BY_FIN) {
          transport_code = count;
          valid = response.eof();
          break;
        }
        if (count < 0) {
          transport_code = count;
          valid = false;
          break;
        }
        const auto reading = esp_timer_get_time();
        if (first && count) {
          first = false;
          metrics.first_byte.record(reading - sent);
        }
        if (count && !response.feed(buffer, count)) {
          stage = "http_framing";
          valid = false;
          break;
        }
        parse_us += uint32_t(esp_timer_get_time() - reading);
      }
      metrics.parse.record(parse_us);
      header_status = response.status();
      if (valid && response.done() && current == r.token) {
        result.status = response.status();
        result.body = response.body();
        reusable = response.reusable();
      }
    }
    --active_;
  } else if (transport_code && !reused) {
    // Failure before the *first* HTTP write. A zero-byte TLS write can
    // already own an in-flight record, so sent_bytes is not a retry guard.
    setup_fault = tunnel_fault(transport);
    transient_setup = setup_interrupted(setup_fault);
    if (setup_fault.stage) stage = setup_fault.stage;
  }
  metrics.status = result.status;
  const auto finished = esp_timer_get_time();
  metrics.elapsed_ms = uint32_t((finished - started) / 1000);
  if (current != r.token) {
    metrics.stage = "cancelled";
  } else if (result.status) {
    metrics.stage = "done";
    if (result.status >= 400) metrics.failed("http", result.status);
  } else {
    metrics.stage = stage;
    if (setup_fault.reason) metrics.failed(setup_fault.reason, setup_fault.code);
    else metrics.failed(uint64_t(finished / 1000) >= r.deadline ? "deadline" : stage,
                        transport_code);
  }
  if (!result.status && current == r.token)
    ESP_LOGW("pikoo", "backend transport stage=%s sent=%u code=%d "
                      "proxy_http=%d header_http=%d",
             stage, unsigned(sent_bytes), transport_code,
             tunnel_status(transport), header_status);
  mbedtls_platform_zeroize(wire.data(), wire.size());
  if (reusable && (!image.data || reuse_image_) && current == r.token && scope == r.scope) {
    connection.transport = transport;
    connection.origin = host;
    connection.proxy_url = network.proxy_url;
    connection.proxy_basic = network.proxy_basic;
    connection.scope = r.scope;
    connection.expires = uint64_t(esp_timer_get_time() / 1000) + 15000;
  } else if (reused) {
    connection.reset();
  } else {
    esp_transport_destroy(transport);
  }
  return result;
}
HttpResult HttpClient::request(const HttpRequest &r, const NetworkConfig &configured,
                               const std::atomic<uint64_t> &current,
                               const std::atomic<uint64_t> &scope,
                               JpegBody image, Notify progress) {
  if ((image.data || image.size) && !image.valid()) return {r.token, 0, {}};
  if (r.direct_search && (r.purpose != HttpPurpose::Search || image.data ||
                          r.url != DeepSeekSearchUrl))
    return {r.token, 0, {}};
  // Resolve the route before choosing a reusable connection. Neither the
  // proxy address nor its credentials travel with a direct search.
  const NetworkConfig direct{};
  const auto &network = r.direct_search ? direct : configured;
  bool transient_setup = false;
  auto result = once(r, network, current, scope, image, progress, transient_setup);
  const auto now = uint64_t(esp_timer_get_time() / 1000);
  // A Live ticket or search can incur usage even if its response never
  // reaches us. Only repeat a transient setup failure before POST. Reuse
  // the original absolute deadline and respect both cancellation fences.
  const bool guarded = r.purpose != HttpPurpose::Backend;
  if (!image.data && (guarded ? transient_setup : r.retry_transport) &&
      !result.status && current == r.token && scope == r.scope &&
      now < r.deadline && r.deadline - now > (guarded ? 4000u : 1500u)) {
    ESP_LOGW("pikoo", "backend transport retry=1");
    ++lane(r.purpose, false).retries;
    connection.reset();
    result = once(r, network, current, scope, {}, progress, transient_setup);
  }
  return result;
}
} // namespace pikoo
