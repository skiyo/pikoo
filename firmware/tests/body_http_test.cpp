#include "../platform/esp32/main/agent_http.hpp"
#include "../platform/esp32/main/agent_tunnel.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
#include <vector>
#include <thread>
#include <condition_variable>
#include <mutex>
#include <chrono>
struct MockTransport {
  int attempt;
  const char *pending = nullptr;
  int pending_size = 0;
  bool waited = false;
};
namespace {
std::mutex mock_mutex;
std::condition_variable overlap;
bool image_waiting = false, ordinary_done = false;
int attempts = 0, mode = 0;
bool saw_proxy_address = false, saw_proxy_auth = false;
int64_t clock_us = 1000000;
std::atomic<uint64_t> token{1}, scope{1};
std::atomic<int> connect_budget{};
std::vector<std::string> wires;
std::vector<uint8_t> progress;
size_t expected_body = 0;
void check_progress(uint64_t id, uint8_t percent) {
  assert(id == token && percent <= 100);
  if (progress.empty()) {
    assert(percent == 0);
  } else {
    assert(percent > progress.back());
    auto split = wires.front().find("\r\n\r\n");
    assert(split != std::string::npos);
    const size_t accepted = wires.front().size() - split - 4;
    assert(percent == 100 * accepted / expected_body);
  }
  progress.push_back(percent);
}
} // namespace
int64_t esp_timer_get_time() { return clock_us; }
int esp_transport_destroy(esp_transport_handle_t t) {
  delete t;
  return 0;
}
int esp_transport_poll_read(esp_transport_handle_t, int) { return 0; }
int esp_transport_connect(esp_transport_handle_t t, const char *, int, int timeout) {
  connect_budget = timeout;
  if (mode == 17) return -1;
  if (mode >= 11 && mode <= 15 && t->attempt == 1) {
    clock_us += mode == 13 ? 11500000 : 5200000;
    if (mode == 14) ++token;
    if (mode == 15) ++scope;
    return -1;
  }
  return 0;
}
int esp_transport_write(esp_transport_handle_t t, const char *p, int n, int timeout) {
  if (mode == 16) return -1;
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
  std::lock_guard<std::mutex> guard(mock_mutex);
  if (mode == 9) {
    // Simulate partial writes followed by a disconnect mid-body.
    if (wires.front().size() >= 100000) return -1;
    n = std::min(n, 317);
  }
  wires[t->attempt - 1].append(p, n);
  return n;
}
int esp_transport_read(esp_transport_handle_t t, char *p, int n, int) {
  if (mode == 8 && t->attempt == 2)
    assert(pikoo::HttpClient::active() == 2);
  if (mode == 8 && t->attempt == 1) {
    std::unique_lock<std::mutex> lock(mock_mutex);
    image_waiting = true;
    overlap.notify_one();
    assert(overlap.wait_for(lock, std::chrono::seconds(5), [] { return ordinary_done; }));
  }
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
  if (mode==10) response="HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: keep-alive\r\n\r\n{}";
  assert(int(std::strlen(response)) <= n);
  std::memcpy(p, response, std::strlen(response));
  return std::strlen(response);
}
namespace pikoo {
esp_transport_handle_t service_transport(const NetworkConfig &route, TransportAccess access) {
  assert(access == TransportAccess::Exclusive);
  std::lock_guard<std::mutex> lock(mock_mutex);
  saw_proxy_address = !route.proxy_url.empty();
  saw_proxy_auth = !route.proxy_basic.empty();
  wires.emplace_back();
  return new MockTransport{++attempts};
}
int tunnel_status(esp_transport_handle_t) { return 0; }
ConnectionFault tunnel_fault(esp_transport_handle_t) {
  if (mode == 12) return {"service_tls", 1, "tls_error"};
  return {"service_tls", -99, "tls_peer_closed"};
}
} // namespace pikoo
int main() {
  pikoo::HttpClient client;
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
    auto result = client.request(r, {}, token, scope);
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
    client.idle(scope);
  }
  // A search or a Live ticket is never replayed after the first HTTP
  // write, even if the underlying TLS write reports an immediate error.
  for (auto purpose : {pikoo::HttpPurpose::LiveTicket, pikoo::HttpPurpose::Search}) {
    auto &lane = purpose == pikoo::HttpPurpose::LiveTicket ?
        pikoo::runtime::ticket_net : pikoo::runtime::search_net;
    const auto other = pikoo::runtime::backend_net.attempts.load();
    for (int test : {11,12,13,14,15,16,17,0,1}) {
      mode = test;
      attempts = 0;
      wires.clear();
      clock_us = 1000000;
      token = scope = 1;
      pikoo::HttpRequest request{1,16000,r.url,"","{}",1,false,purpose};
      if (mode == 0 || mode == 16) request.retry_transport = true;
      auto result = client.request(request, {}, token, scope);
      assert(pikoo::runtime::backend_net.attempts == other);
      if (mode == 11) {
        assert(attempts == 2 && wires[0].empty() && !wires[1].empty());
        assert(connect_budget == 9800 && result.status == 200);
        assert(lane.retries == 1 && lane.fault_code == -99 && lane.first_byte.calls);
      } else {
        assert(result.status == (mode == 1 ? 503 : 0));
        assert(attempts == (mode == 17 ? 2 : 1));
        if (mode == 0 || mode == 1) assert(!wires.front().empty());
        else assert(wires.front().empty());
        if (mode == 12) {
          assert(std::string(lane.stage.load()) == "service_tls" && lane.fault_code == 1);
          assert(!lane.first_byte.calls && !lane.send.calls);
        }
      }
    }
  }
  // One worker can switch proxy -> direct -> proxy inside the same task.
  // Even a healthy pooled connection to the very same origin must be fenced.
  {
    pikoo::HttpClient http;
    pikoo::NetworkConfig proxy{"https://proxy.example.com", "fixture-proxy"};
    pikoo::HttpRequest q{1, 30000, pikoo::DeepSeekSearchUrl, "Bearer fixture-search",
                         "{}", ++scope, false, pikoo::HttpPurpose::Search};
    mode = 10;
    token = 1;
    clock_us = 1000000;
    attempts = 0;
    wires.clear();
    for (bool direct : {false, true, false}) {
      q.direct_search = direct;
      const int before = attempts;
      assert(http.request(q, proxy, token, scope).status == 200);
      assert(attempts == before + 1 && saw_proxy_address == !direct && saw_proxy_auth == !direct);
      assert(pikoo::runtime::search_net.proxied == !direct);
      assert(wires.back().find("fixture-proxy") == std::string::npos);
    }
    q.direct_search = true;
    q.purpose = pikoo::HttpPurpose::Backend;
    assert(!http.request(q, proxy, token, scope).status);
    q.purpose = pikoo::HttpPurpose::Search;
    q.url += "?redirect=1";
    assert(!http.request(q, proxy, token, scope).status && attempts == 3);
    q.url = pikoo::DeepSeekSearchUrl;
    mode = 11;
    attempts = 0;
    wires.clear();
    assert(http.request(q, proxy, token, scope).status == 200);
    assert(attempts == 2 && !saw_proxy_address && !saw_proxy_auth);
  }
  // Only opted-in background calls over a proxy get the additional setup
  // allowance. A summary's absolute deadline and Live setup still win.
  {
    pikoo::NetworkConfig proxy;
    proxy.proxy_url = "https://proxy.example.com";
    auto check = [&](bool background, bool proxied, uint64_t deadline, int expected) {
      pikoo::HttpClient http;
      http.allow_background_setup(background);
      mode = 1;
      wires.clear();
      attempts = connect_budget = 0;
      clock_us = 1000000;
      token = 1;
      auto request = r;
      request.deadline = deadline;
      request.scope = scope;
      request.body = "{}";
      const auto result = http.request(request, proxied ? proxy : pikoo::NetworkConfig{}, token, scope);
      assert(result.status == 503 && attempts == 1 && connect_budget == expected);
    };
    check(false, true, 30000, 15000);
    check(true, false, 30000, 15000);
    check(true, true, 30000, pikoo::BackgroundConnectMs);
    check(true, true, 9000, 8000);
  }
  // Synthetic maximum JPEG, WANT_WRITE and no automatic image replay.
  std::vector<uint8_t> raw(pikoo::JpegBody::MaxBytes, 0xff);
  pikoo::JpegBody jpeg{raw.data(), raw.size()};
  r.body = "prefix";
  r.scope = scope;
  r.retry_transport = true;
  expected_body = r.body.size() + jpeg.extra_bytes();
  for (int m : {5, 6, 9}) {
    mode = m;
    attempts = 0;
    wires.clear();
    clock_us = 1000000;
    progress.clear();
    auto result = client.request(r, {}, token, scope, jpeg, check_progress);
    assert(attempts == 1 && result.status == (mode == 5 ? 200 : 0));
    if (m == 9) {
      assert(progress.size() > 1 && progress.back() < 100);
      continue;
    }
    assert(progress.size() == 101 && progress.back() == 100);
    auto begin = wires.front().find("\r\n\r\n") + 4;
    assert(wires.front().size() - begin == r.body.size() + jpeg.extra_bytes());
    assert(wires.front().find("Content-Length: " + std::to_string(wires.front().size() - begin)
                              + "\r\n") != std::string::npos);
    assert(wires.front().substr(begin) == r.body + std::string(349525, '/') + "w==\"}]}]}");
    assert(!client.connected());
  }
  jpeg.size++;
  assert(!client.request(r, {}, token, scope, jpeg).status && attempts == 1);
  // Only the dedicated image owner opts into a scoped connection. A
  // failed reused socket must never replay even one byte on another socket.
  {
    pikoo::HttpClient vision;
    vision.allow_image_reuse(true);
    jpeg.size = raw.size();
    mode = 10;
    attempts = 0;
    wires.clear();
    clock_us = 1000000;
    assert(vision.request(r, {}, token, scope, jpeg).status == 200);
    assert(vision.connected() && attempts == 1);
    const auto wire = wires[0];
    assert(vision.request(r, {}, token, scope, jpeg).status == 200);
    assert(attempts == 1 && wires[0] == wire + wire);
    ++scope;
    vision.idle(scope);
    assert(!vision.connected());
    r.scope = scope;
    assert(vision.request(r, {}, token, scope, jpeg).status == 200 && attempts == 2);
    mode = 6;
    assert(!vision.request(r, {}, token, scope, jpeg).status);
    assert(attempts == 2 && !vision.connected());
  }
  // Hold vision in read while an unrelated inference completes. Cancelling
  // vision must leave the backend token, response and wire untouched.
  mode = 8;
  jpeg.size = raw.size();
  for (int i = 0; i < 100; ++i) {
    attempts = 0;
    image_waiting = ordinary_done = false;
    wires.clear();
    std::atomic<uint64_t> vision{1}, vision_scope{123};
    auto picture = r;
    picture.scope = vision_scope;
    auto ordinary = r;
    ordinary.body = "ordinary";
    pikoo::HttpResult result;
    std::thread worker([&] {
      pikoo::HttpClient isolated;
      result = isolated.request(picture, {}, vision, vision_scope, jpeg);
    });
    {
      std::unique_lock<std::mutex> lock(mock_mutex);
      assert(overlap.wait_for(lock, std::chrono::seconds(5), [] { return image_waiting; }));
    }
    if (i % 2) vision = 0;
    assert(client.request(ordinary, {}, token, scope).status == 200);
    {
      std::lock_guard<std::mutex> lock(mock_mutex);
      ordinary_done = true;
    }
    overlap.notify_one();
    worker.join();
    assert(!pikoo::HttpClient::active());
    assert(result.status == (i % 2 ? 0 : 200));
    assert(attempts == 2 && wires[0].find("ordinary") == std::string::npos);
    assert(wires[1].substr(wires[1].find("\r\n\r\n") + 4) == "ordinary");
  }
  std::cout << "PASS: 100 overlapping maximum JPEG / reasoning requests with 50 cancellations\n";
  std::cout << "Inference transport retry, same request, cancellation, "
               "deadline and HTTP error checks passed\n";
}
