// SPDX-License-Identifier: Apache-2.0
// HTTP runs on its own task. Only pass bounded commands to the session task.
// In particular httpd_stop() must never hold the mailbox mutex.
struct Portal {
  std::mutex mutex;
  std::string token, state;
  std::optional<Command> command;
  httpd_handle_t server = nullptr;

  void publish(const Profiles &book, const Scan &nearby, const char *status) {
    auto data = public_state(book, nearby, token, status);
    std::lock_guard<std::mutex> lock(mutex);
    state.swap(data);
  }
  std::optional<Command> take() {
    std::lock_guard<std::mutex> lock(mutex);
    return std::exchange(command, std::nullopt);
  }
  static bool from_hotspot(httpd_req_t *req) {
    char host[32]{};
    if (httpd_req_get_hdr_value_str(req, "Host", host, sizeof host) != ESP_OK ||
        (strcmp(host, "192.168.4.1") && strcmp(host, "192.168.4.1:80")))
      return false;
    int fd = httpd_req_to_sockfd(req);
    // ESP-IDF uses a dual-stack listener when IPv6 is configured. lwIP
    // represents IPv4 peers on this socket with a mapped IPv6 address.
    auto address = [](const sockaddr_storage &addr) -> uint32_t {
      if (addr.ss_family == AF_INET)
        return ntohl(
            reinterpret_cast<const sockaddr_in *>(&addr)->sin_addr.s_addr);
#if CONFIG_LWIP_IPV6
      if (addr.ss_family == AF_INET6) {
        auto bytes =
            reinterpret_cast<const sockaddr_in6 *>(&addr)->sin6_addr.s6_addr;
        static constexpr uint8_t mapped[12] = {0, 0, 0, 0, 0,   0,
                                               0, 0, 0, 0, 255, 255};
        if (!memcmp(bytes, mapped, 12)) {
          uint32_t ip;
          memcpy(&ip, bytes + 12, sizeof ip);
          return ntohl(ip);
        }
      }
#endif
      return 0;
    };
    sockaddr_storage local{}, peer{};
    socklen_t n = sizeof local;
    if (getsockname(fd, reinterpret_cast<sockaddr *>(&local), &n) ||
        address(local) != 0xc0a80401u)
      return false;
    n = sizeof peer;
    return !getpeername(fd, reinterpret_cast<sockaddr *>(&peer), &n) &&
           (address(peer) >> 8) == 0xc0a804u;
  }
  static esp_err_t serve(httpd_req_t *req) {
    auto &self = *static_cast<Portal *>(req->user_ctx);
    if (!from_hotspot(req))
      return ESP_FAIL;
    // No cross-origin access, external scripts, forms or framing.
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "X-Content-Type-Options", "nosniff");
    httpd_resp_set_hdr(
        req, "Content-Security-Policy",
        "default-src 'none'; script-src 'unsafe-inline'; style-src "
        "'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'; "
        "form-action 'none'; base-uri 'none'");
    if (req->method == HTTP_GET) {
      if (!strcmp(req->uri, "/")) {
        httpd_resp_set_type(req, "text/html; charset=utf-8");
        return httpd_resp_send(req, Page, sizeof(Page) - 1);
      }
      if (strcmp(req->uri, "/state"))
        return ESP_FAIL;
      std::string data;
      {
        std::lock_guard<std::mutex> lock(self.mutex);
        data = self.state;
      }
      httpd_resp_set_type(req, "application/json");
      return httpd_resp_send(req, data.data(), data.size());
    }
    if (req->method != HTTP_POST || strcmp(req->uri, "/action") ||
        !req->content_len || req->content_len > 112)
      return ESP_FAIL;
    char origin[48]{}, supplied[32]{};
    if (httpd_req_get_hdr_value_str(req, "Origin", origin, sizeof origin) !=
            ESP_OK ||
        strcmp(origin, "http://192.168.4.1") ||
        httpd_req_get_hdr_value_str(req, "X-Pikoo", supplied,
                                    sizeof supplied) != ESP_OK ||
        self.token != supplied)
      return ESP_FAIL;
    std::string body(req->content_len, '\0');
    size_t used = 0;
    while (used < body.size()) {
      int n = httpd_req_recv(req, body.data() + used, body.size() - used);
      if (n <= 0)
        return ESP_FAIL;
      used += n;
    }
    auto cmd = parse_command(body);
    mbedtls_platform_zeroize(body.data(), body.size());
    if (!cmd)
      return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "invalid");
    {
      std::lock_guard<std::mutex> lock(self.mutex);
      if (self.command)
        return ESP_FAIL;
      self.command = std::move(cmd);
    }
    return httpd_resp_sendstr(req, "ok");
  }
  bool start() {
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.stack_size = 8192;
    cfg.max_open_sockets = 3;
    cfg.max_resp_headers = 5;
    cfg.lru_purge_enable = true;
    cfg.recv_wait_timeout = 2;
    cfg.send_wait_timeout = 2;
    if (httpd_start(&server, &cfg) != ESP_OK) {
      server = nullptr;
      return false;
    }
    for (const char *path : {"/", "/state", "/action"}) {
      httpd_uri_t rule{};
      rule.uri = path;
      rule.method = !strcmp(path, "/action") ? HTTP_POST : HTTP_GET;
      rule.handler = serve;
      rule.user_ctx = this;
      if (httpd_register_uri_handler(server, &rule) != ESP_OK)
        return false;
    }
    return true;
  }
  void stop() {
    if (server)
      httpd_stop(server);
    server = nullptr;
    command.reset();
    token.clear();
    state.clear();
  }
};
