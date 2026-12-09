#include "../platform/esp32/main/agent_http.hpp"
#include "../platform/esp32/main/agent_tunnel.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
#include <vector>
struct MockTransport {
  int attempt;
  const char *pending = nullptr;
  int pending_size = 0;
  bool waited = false;
};
namespace {
int attempts = 0, mode = 0;
int64_t clock_us = 1000000;
std::atomic<uint64_t> token{1}, scope{1};
std::vector<std::string> wires;
} // namespace
int64_t esp_timer_get_time() { return clock_us; }
int esp_transport_destroy(esp_transport_handle_t t) {
  delete t;
  return 0;
}
int esp_transport_poll_read(esp_transport_handle_t, int) { return 0; }
int esp_transport_connect(esp_transport_handle_t, const char *, int, int) {
  return 0;
}
int esp_transport_write(esp_transport_handle_t t, const char *p, int n, int timeout) {
  if (mode == 7) {
    clock_us += int64_t(timeout) * 1000;
    return 0;
  }
  if (mode == 5 && n >= 1024 && !t->waited) {
    t->pending = p;
    t->pending_size = n;
    t->waited = true;
    clock_us += int64_t(timeout) * 1000;
    return 0;
  }
  if (t->pending) {
    assert(t->pending == p && t->pending_size == n);
    t->pending = nullptr;
    n = 1024;
  }
  wires[t->attempt - 1].append(p, n);
  return n;
}
int esp_transport_read(esp_transport_handle_t t, char *p, int n, int) {
  if (mode == 2) {
    ++token;
    return -1;
  }
  if (mode == 3) {
    clock_us = 31000000;
    return -1;
  }
  if (mode == 4 || mode == 6 || (mode == 0 && t->attempt == 1))
    return -1;
  const char *response = mode == 1 ? "HTTP/1.1 503 Busy\r\nContent-Length: "
                                     "2\r\nConnection: close\r\n\r\n{}"
                                   : "HTTP/1.1 200 OK\r\nContent-Length: "
                                     "2\r\nConnection: close\r\n\r\n{}";
  assert(int(std::strlen(response)) <= n);
  std::memcpy(p, response, std::strlen(response));
  return std::strlen(response);
}
namespace pikoo {
esp_transport_handle_t service_transport(const NetworkConfig &) {
  wires.emplace_back();
  return new MockTransport{++attempts};
}
int tunnel_status(esp_transport_handle_t) { return 0; }
} // namespace pikoo
int main() {
  pikoo::HttpRequest r{
      1,    30000, "https://model.example.com/v1/responses", "Bearer TEST_ONLY",
      "{}", 1};
  for (mode = 0; mode < 8; ++mode) {
    attempts = 0;
    wires.clear();
    clock_us = 1000000;
    token = 1;
    r.scope = scope;
    r.retry_transport = mode < 5;
    r.body = mode >= 5 ? std::string(60 * 1024, 'x') : "{}";
    auto result = pikoo::service_request(r, {}, token, scope);
    if (mode == 0) {
      assert(result.status == 200 && attempts == 2);
      assert(wires.size() == 2 && wires[0] == wires[1]);
    }
    if (mode == 1)
      assert(result.status == 503 && attempts == 1);
    if (mode == 2 || mode == 3)
      assert(result.status == 0 && attempts == 1);
    if (mode == 4)
      assert(result.status == 0 && attempts == 2);
    if (mode == 5) {
      assert(result.status == 200 && attempts == 1);
      const auto body = wires[0].find("\r\n\r\n");
      assert(body != std::string::npos && wires[0].substr(body + 4) == r.body);
    }
    if (mode == 6 || mode == 7)
      assert(result.status == 0 && attempts == 1);
    ++scope;
    pikoo::service_request_idle(scope);
  }
  std::cout << "Inference transport retry, same request, cancellation, "
               "deadline and HTTP error checks passed\n";
}
