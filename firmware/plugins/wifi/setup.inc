// SPDX-License-Identifier: Apache-2.0
// Called only by the session task with the radio lock held.
std::string random_text(size_t n) {
  static constexpr char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
  static_assert(sizeof alphabet == 33);
  std::string s(n, ' ');
  esp_fill_random(s.data(), s.size());
  for (char &c : s)
    c = alphabet[uint8_t(c) & 31];
  return s;
}
void publish() {
  saved_count = book.saved.size();
  portal.publish(book, nearby, setup.status);
}
void refresh(uint64_t now) {
  setup.status = scan(now) ? "scanning" : "scan_failed";
  publish();
}
void close_hotspot() {
  // Stop RF before waiting for a browser with a pending request.
  stop_radio();
  portal.stop();
  esp_wifi_set_mode(WIFI_MODE_STA);
  nearby.clear();
  card = {};
  setup = {};
  phone = false;
  setup_mode = false;
  if (dirty_order && retries_left) retry_order_at=ms()+250;
}
bool open_hotspot(uint64_t now) {
  if (!hotspot)
    hotspot = esp_netif_create_default_wifi_ap();
  if (!hotspot)
    return false;
  // Start the station radio without associating, so the hardware RNG has
  // live RF entropy. Never advertise an AP until its WPA2 key is installed.
  if (esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK || esp_wifi_start() != ESP_OK)
    return false;
  card.name = "PIKOO-" + random_text(6);
  card.password = random_text(16);
  portal.token = random_text(24);
  if (esp_wifi_stop() != ESP_OK || esp_wifi_set_mode(WIFI_MODE_APSTA) != ESP_OK)
    return false;
  wifi_config_t cfg{};
  memcpy(cfg.ap.ssid, card.name.data(), card.name.size());
  cfg.ap.ssid_len = card.name.size();
  memcpy(cfg.ap.password, card.password.data(), card.password.size());
  cfg.ap.max_connection = 1;
  cfg.ap.channel = 1;
  cfg.ap.authmode = WIFI_AUTH_WPA2_PSK;
  auto r = esp_wifi_set_config(WIFI_IF_AP, &cfg);
  mbedtls_platform_zeroize(&cfg, sizeof cfg);
  if (r != ESP_OK || esp_wifi_start() != ESP_OK)
    return false;
  setup.start(now);
  clear_events();
  phase = Phase::Portal;
  running = true;
  setup_mode = true;
  refresh(now);
  return portal.start();
}
void setup_tick(uint64_t now) {
  auto cmd = portal.take();
  if (setup.expired(now) || (cmd && cmd->kind == Command::Exit)) {
    close_hotspot();
    return;
  }
  if (setup.complete)
    return;
  if (phase == Phase::Scanning) {
    if (scan_done.exchange(false)) {
      nearby = records();
      phase = Phase::Portal;
      setup.status = "idle";
      publish();
    } else if (now >= deadline) {
      stop_scan();
      phase = Phase::Portal;
      setup.status = "scan_failed";
      publish();
    }
    return;
  }
  if (setup.testing_until) {
    const bool valid = got_ip.exchange(false) && associated(setup.pending);
    // A disconnect queued in the same poll wins over an old DHCP event.
    const bool lost = failed.exchange(false);
    if (valid || lost || now >= setup.testing_until) {
      setup.finish(book, valid && !lost ? setup.pending.ssid : std::string{}, now);
      if (setup.complete) clear_order_retry();
      esp_wifi_disconnect();
      set_profile({});
      publish();
    }
    return;
  }
  if (!cmd)
    return;
  setup.until = now + Setup::IdleMs;
  if (cmd->kind == Command::ScanAgain) {
    refresh(now);
    return;
  }
  if (cmd->kind == Command::Forget)
  {
    const bool saved=book.remove(cmd->profile.ssid);
    if (saved) clear_order_retry();
    setup.status=saved ? "removed" : "storage";
  }
  else if (cmd->kind == Command::Join &&
           setup.begin(std::move(cmd->profile), now) &&
           !join(setup.pending))
    setup.finish(book, {}, now);
  publish();
}
