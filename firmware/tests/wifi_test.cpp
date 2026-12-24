// SPDX-License-Identifier: Apache-2.0
// Drive the shipping station, AP and HTTP handlers with fake IDF events.
#include "wifi_stubs.hpp"
#include "wifi_extension.cpp"
#include "lcd147_render.hpp"
#include <iostream>
using namespace pikoo;
using namespace pikoo::wifi;
namespace {
bool writable = true;
WifiProfiles flash;
unsigned commits = 0;
bool persist(const WifiProfiles &p) {
  if (!writable)
    return false;
  ++commits;
  flash = p;
  return true;
}
void event(int id) {
  on_event(nullptr, id == IP_EVENT_STA_GOT_IP ? IP_EVENT : WIFI_EVENT, id,
           nullptr);
}
void tick(unsigned delta = 80) {
  fake::time_ms += delta;
  pikoo::wifi::poll(fake::time_ms);
}
httpd_req_t request(const std::string &body) {
  httpd_req_t r;
  r.user_ctx = &portal;
  r.uri = "/action";
  r.method = HTTP_POST;
  r.headers["X-Pikoo"] = portal.token;
  r.body = body;
  r.content_len = body.size();
  return r;
}
void action(const std::string &b) {
  assert(fake::server);
  auto r = request(b);
  assert(Portal::serve(&r) == ESP_OK && r.reply == "ok");
  tick();
}
void standby() {
  assert(!fake::up && !fake::server && !setting_up() && !connected() &&
         !radio_running());
  auto scans = fake::scans;
  auto joins = fake::joins.size();
  for (unsigned i = 0; i < 500; ++i)
    tick(5000);
  assert(!fake::up && fake::scans == scans && fake::joins.size() == joins);
}
void setup_start() {
  assert(start_setup(fake::time_ms));
  assert(setting_up() && !connected() && fake::server &&
         fake::mode == WIFI_MODE_APSTA);
  auto card = setup_screen();
  assert(card.password.size() == 16 && card.name.size() == 12);
  assert(!start_setup(fake::time_ms) && set_enabled(true) != ESP_OK);
  fake::visible = {{"fixture", WIFI_AUTH_WPA2_PSK, -55},
                   {"<span> & +", WIFI_AUTH_OPEN, -70}};
  event(WIFI_EVENT_SCAN_DONE);
  tick();
  event(WIFI_EVENT_AP_STACONNECTED);
  assert(setup_screen().step == 1 && setup_screen().password.empty());
}
void check_handlers() {
  auto r = request("scan");
  r.uri = "/state";
  r.method = HTTP_GET;
  for (bool mapped : {false, true}) {
    fake::v6 = mapped;
    assert(Portal::serve(&r) == ESP_OK);
    assert(r.reply.find("fixture") != std::string::npos);
    assert(r.reply.find("password") == std::string::npos &&
           r.reply.find("secret") == std::string::npos);
    auto o = parse(r.reply);
    assert(o && cJSON_GetArraySize(o.get()) == 4 &&
           text(o.get(), "token") == portal.token);
    fake::local = 0x0a000005;
    assert(Portal::serve(&r) != ESP_OK);
    fake::local = 0xc0a80401;
    fake::peer = 0x0a000005;
    assert(Portal::serve(&r) != ESP_OK);
    fake::peer = 0xc0a80402;
  }
  for (auto key : {"Origin", "Host", "X-Pikoo"}) {
    auto bad = request("forget\nHome");
    bad.headers[key] = "other";
    assert(Portal::serve(&bad) != ESP_OK && !portal.take());
  }
  for (std::string body :
       {"join\nTest\n1234", "join\n\n", "join\nx\nbad\npassword", "forget\n",
        "clear", "agent forget", "join\n\xff\n"}) {
    auto bad = request(body);
    assert(Portal::serve(&bad) != ESP_OK && !portal.take());
  }
  auto big = request(std::string(1024, 'x'));
  assert(Portal::serve(&big) != ESP_OK && !portal.take());
  assert(std::string(Page).find("innerHTML") == std::string::npos);
}
void roam() {
  initialize({{"Home", "secret01"}, {"Away", "secret02"}, {"Weak", "secret03"}},
             persist);
  assert(configure([] { ++fake::losses; }) == ESP_OK);
  standby();
  assert(set_enabled(true) == ESP_OK && fake::joins.back() == "Home");
  assert(!fake::clock_active && !fake::clock_starts);
  assert(!start_setup(fake::time_ms));
  event(WIFI_EVENT_STA_DISCONNECTED);
  tick();
  tick(170);
  assert(fake::losses == 0 && fake::scans == 1 && !setting_up());
  fake::visible = {
      {"Unknown", WIFI_AUTH_OPEN, -10},  {"Weak", WIFI_AUTH_WPA2_PSK, -76},
      {"Home", WIFI_AUTH_WPA2_PSK, -21}, {"Away", WIFI_AUTH_OPEN, -10},
      {"Away", WIFI_AUTH_WPA2_PSK, -61}, {"Away", WIFI_AUTH_WPA2_PSK, -60}};
  event(WIFI_EVENT_SCAN_DONE);
  tick();
  assert(fake::joins.back() == "Away" && fake::joins.size() == 2);
  fake::linked = {"Away", WIFI_AUTH_WPA2_PSK, -63};
  fake::ip = false;
  event(IP_EVENT_STA_GOT_IP);
  tick();
  assert(!connected() && commits == 0);
  assert(!fake::clock_starts);
  fake::ip = true;
  event(IP_EVENT_STA_GOT_IP);
  tick();
  assert(connected() && commits == 1 && flash[0].ssid == "Away" &&
         rssi() == -63);
  assert(fake::clock_active && fake::clock_server == "time.cloudflare.com");
  check_clock(fake::time_ms + 2099, false);
  assert(fake::clock_starts == 1);
  check_clock(fake::time_ms + 2100, false);
  assert(fake::clock_active && fake::clock_server == "ntp.aliyun.com");
  check_clock(fake::time_ms + 9000, false);
  assert(fake::clock_starts == 2);
  event(WIFI_EVENT_STA_DISCONNECTED);
  tick();
  assert(!connected() && fake::losses == 1);
  assert(!fake::clock_active && !clock_fallback_at);
  assert(set_enabled(false) == ESP_OK);
  standby();
  initialize(flash, persist);
  assert(set_enabled(true) == ESP_OK && fake::joins.back() == "Away");
  event(IP_EVENT_STA_GOT_IP);
  tick();
  assert(connected() && commits == 1);
  check_clock(fake::time_ms + 50, true);
  check_clock(fake::time_ms + 9000, false);
  assert(fake::clock_starts == 3 && fake::clock_server == "time.cloudflare.com");
  assert(set_enabled(false) == ESP_OK);
  fake::reject_clock = true;
  assert(set_enabled(true) == ESP_OK);
  event(IP_EVENT_STA_GOT_IP);
  tick();
  assert(connected() && !fake::clock_active);
  fake::reject_clock = false;
  check_clock(fake::time_ms + 250, false);
  assert(fake::clock_active && fake::clock_server == "ntp.aliyun.com");
  assert(set_enabled(false) == ESP_OK && !fake::clock_active);
  assert(set_enabled(true) == ESP_OK);
  tick(4501);
  tick(161);
  event(WIFI_EVENT_SCAN_DONE);
  tick();
  tick(3001);
  assert(!connected() && !setting_up() && !fake::server);
  assert(set_enabled(false) == ESP_OK);
  standby();
}
void failed_promotion() {
  initialize({{"Home","secret01"},{"Away","secret02"}},persist);
  auto previous=commits;
  auto failures=promotion_errors();
  assert(set_enabled(true)==ESP_OK);
  event(WIFI_EVENT_STA_DISCONNECTED); tick(); tick(170);
  fake::visible={{"Away",WIFI_AUTH_WPA2_PSK,-55}};
  event(WIFI_EVENT_SCAN_DONE); tick();
  fake::linked={"Away",WIFI_AUTH_WPA2_PSK,-55};
  fake::ip=true;
  writable=false;
  event(IP_EVENT_STA_GOT_IP); tick();
  assert(connected() && promotion_pending() && promotion_errors()==failures+1);
  tick(5000);
  assert(!promotion_deadline() && commits==previous);
  assert(set_enabled(false)==ESP_OK);
  tick(251);
  assert(promotion_errors()==failures+2 && !connected());
  writable=true;
  tick(1001);
  assert(commits==previous+1 && !promotion_pending() && !promotion_deadline() &&
         flash.front().ssid=="Away" && !running);
}
void phone_flow() {
  auto clocks = fake::clock_starts;
  auto joins = fake::joins.size();
  fake::fail_server = true;
  assert(!start_setup(fake::time_ms));
  standby();
  fake::fail_server = false;
  setup_start();
  check_handlers();
  assert(fake::joins.size() == joins);
  auto old = request("exit");
  action("join\nHome\nwrong000");
  assert(fake::joins.back() == "Home" && !connected());
  event(WIFI_EVENT_STA_DISCONNECTED);
  tick();
  assert(std::string(setup.status) == "failed" &&
         flash[1].password == "secret01" && commits == 1);
  action("join\nHome\nwrong001");
  fake::linked = {"Away", WIFI_AUTH_WPA2_PSK, -35};
  event(IP_EVENT_STA_GOT_IP);
  tick();
  tick(12000);
  assert(std::string(setup.status) == "failed" && commits == 1);
  action("join\nHome\nwrong002");
  fake::linked = {"Home", WIFI_AUTH_WPA2_PSK, -50};
  event(IP_EVENT_STA_GOT_IP);
  event(WIFI_EVENT_STA_DISCONNECTED);
  tick();
  assert(std::string(setup.status) == "failed" && commits == 1);
  action("join\nHome\nsecret99");
  writable = false;
  fake::linked = {"Home", WIFI_AUTH_WPA2_PSK, -50};
  event(IP_EVENT_STA_GOT_IP);
  tick();
  assert(std::string(setup.status) == "storage" &&
         book.saved[1].password == "secret01");
  action("forget\nHome");
  assert(count() == 3);
  writable = true;
  action("forget\nWeak");
  assert(count() == 2 && flash.size() == 2);
  action("join\n出行 +%\n密码 +&% ");
  assert(fake::joins.back() == "出行 +%");
  fake::linked = {"出行 +%", WIFI_AUTH_WPA2_PSK, -52};
  event(IP_EVENT_STA_GOT_IP);
  tick();
  assert(!connected() && setup_screen().step == 2 && flash.size() == 3 &&
         flash[0].password == "密码 +&% " && fake::clock_starts == clocks);
  tick(2801);
  standby();
  setup_start();
  assert(Portal::serve(&old) != ESP_OK);
  action("scan");
  tick(4001);
  assert(std::string(setup.status) == "scan_failed");
  auto stop = setup.until;
  for (int i = 0; i < 30; ++i) {
    httpd_req_t state;
    state.uri = "/state";
    state.user_ctx = &portal;
    assert(Portal::serve(&state) == ESP_OK);
    tick(1000);
  }
  assert(setup.until == stop);
  tick(stop - fake::time_ms);
  standby();
  setup_start();
  action("exit");
  standby();
  setup_start();
  action("join\nOther\nsecret04");
  end_setup();
  event(IP_EVENT_STA_GOT_IP);
  standby();
  assert(count() == 3 && flash[0].ssid == "出行 +%");
  assert(fake::clock_starts == clocks && fake::starts == fake::stops);
}

void check_order(std::initializer_list<const char *> names) {
  assert(names.size() == MaxNetworks && count() == names.size());
  assert(flash.size() == names.size() && book.saved.size() == names.size());
  size_t i = 0;
  for (auto name : names) {
    assert(book.saved[i].ssid == name && flash[i].ssid == name);
    assert(book.saved[i].password == flash[i].password);
    ++i;
  }
}

void recency() {
  flash.clear();
  for (size_t i = 0; i < MaxNetworks; ++i)
    flash.push_back({std::to_string(i), ""});
  initialize(flash, persist);
  const auto before = commits;
  // Automatic fallback rescues the oldest entry. Merely seeing 8 does not.
  assert(set_enabled(true) == ESP_OK && fake::joins.back() == "0");
  event(WIFI_EVENT_STA_DISCONNECTED);
  tick();
  tick(170);
  fake::visible = {{"8", WIFI_AUTH_OPEN, -70}, {"9", WIFI_AUTH_OPEN, -40}};
  event(WIFI_EVENT_SCAN_DONE);
  tick();
  assert(fake::joins.back() == "9" && commits == before);
  fake::linked = {"9", WIFI_AUTH_OPEN, -40};
  event(IP_EVENT_STA_GOT_IP);
  tick();
  assert(connected() && set_enabled(false) == ESP_OK);
  initialize(flash, persist);
  auto intact = [&] {
    check_order({"9", "0", "1", "2", "3", "4", "5", "6", "7", "8"});
    assert(commits == before + 1);
  };
  intact();
  setup_start();
  action("join\nnew\n");
  assert(setup.testing_until && fake::joins.back() == "new");
  intact();
  end_setup();
  event(IP_EVENT_STA_GOT_IP);
  standby();
  intact();

  setup_start();
  action("join\nnew\nwrong000");
  event(WIFI_EVENT_STA_DISCONNECTED);
  tick();
  intact();
  action("join\nnew\n");
  fake::linked = {"new", WIFI_AUTH_OPEN, -30};
  event(IP_EVENT_STA_GOT_IP);
  tick(Setup::TestMs);
  intact();
  action("join\nnew\n");
  writable = false;
  event(IP_EVENT_STA_GOT_IP);
  tick();
  assert(std::string(setup.status) == "storage");
  intact();
  writable = true;
  action("join\nnew\n");
  event(IP_EVENT_STA_GOT_IP);
  tick();
  assert(setup.complete && commits == before + 2);
  tick(2801);
  initialize(flash, persist);
  check_order({"new", "9", "0", "1", "2", "3", "4", "5", "6", "7"});

  // Rejoining the head saves no Flash write. Changing the tail's password
  // promotes that SSID without removing any other entry.
  setup_start();
  action("join\nnew\n");
  event(IP_EVENT_STA_GOT_IP);
  tick();
  assert(setup.complete && commits == before + 2);
  tick(2801);
  setup_start();
  action("join\n7\nfixture7");
  fake::linked = {"7", WIFI_AUTH_WPA2_PSK, -52};
  event(IP_EVENT_STA_GOT_IP);
  tick();
  check_order({"7", "new", "9", "0", "1", "2", "3", "4", "5", "6"});
  assert(flash.front().password == "fixture7" && commits == before + 3);
  tick(2801);
  setup_start();
  action("join\nnext\n");
  fake::linked = {"next", WIFI_AUTH_OPEN, -45};
  event(IP_EVENT_STA_GOT_IP);
  tick();
  tick(2801);
  initialize(flash, persist);
  check_order({"next", "7", "new", "9", "0", "1", "2", "3", "4", "5"});
  assert(flash[1].password == "fixture7" && commits == before + 4);
  standby();
}
void qr_check() {
  using namespace board::lcd147;
  SetupCode code;
  assert(!code.encode(std::string(54, 'A')));
  for (bool page : {false, true}) {
    assert(code.encode(page
                           ? "http://192.168.4.1/"
                           : "WIFI:T:WPA;S:PIKOO-67AB23;P:ABCDEFGHIJKLMNOP;;"));
    for (int angle : {0, 90, 180, 270}) {
      auto p = panel(angle);
      const bool wide = p.width > p.height;
      render::View v{angle, Screen::WifiSetup, {}, {}, false, false, false};
      v.ui.target = page;
      uint32_t hash = 2166136261u;
      for (int y = 0; y < 148; ++y)
        for (int x = 0; x < 148; ++x) {
          auto c = render::artwork({x + (wide ? 8 : 12), y + (wide ? 12 : 8)},
                                   p, v, {}, {}, false, nullptr, &code);
          assert(c == 0 || c == 0xffff);
          hash = (hash ^ unsigned(c == 0)) * 16777619u;
        }
      // Independent reference matrices, byte mode V3-L mask 0, 4-module quiet
      // zone.
      assert(hash == (page ? 3914637573u : 1821420229u));
    }
  }
}
} // namespace
int main() {
  qr_check();
  roam();
  phone_flow();
  failed_promotion();
  recency();
  std::cout << "PASS: Wi-Fi roaming, verified LRU replacement, fail-closed "
               "phone provisioning, two QR "
               "codes, timeout and standby\n";
}
