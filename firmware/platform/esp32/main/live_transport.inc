// SPDX-License-Identifier: Apache-2.0
// Session and socket callbacks. Stop TX before releasing transports.

std::string encode(const int16_t *p, size_t bytes) {
  std::string result(4 * ((bytes + 2) / 3) + 1, '\0');
  size_t n = 0;
  mbedtls_base64_encode(reinterpret_cast<unsigned char *>(result.data()),
                        result.size(), &n,
                        reinterpret_cast<const unsigned char *>(p), bytes);
  result.resize(n);
  return result;
}
std::string stringify(cJSON *o) {
  char *p = cJSON_PrintUnformatted(o);
  std::string s = p ? p : "";
  cJSON_free(p);
  cJSON_Delete(o);
  return s;
}
cJSON *event(const char *type) {
  auto o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", type);
  char id[80];
  snprintf(id, sizeof(id), "%s-%08lx-%lu", device_id.c_str(),
           static_cast<unsigned long>(boot_id),
           static_cast<unsigned long>(++serial));
  cJSON_AddStringToObject(o, "event_id", id);
  return o;
}
bool enqueue_control(std::string s) {
  if (!tx_enabled)
    return false;
  std::lock_guard<std::mutex> lock(tx_mutex);
  if (control_queue.size() >= 64) {
    fail_queue(9);
    return false;
  }
  ControlMessage control{connection_epoch.load(), std::move(s), greeting_control, start_control};
#if PIKOO_HAS_CAMERA
  if (agent.sending_photo_detail())
    control.selection = selection_epoch.load();
  if (observation_control)
    control.observation = observation_allowed.load();
#endif
  control_queue.push_back(std::move(control));
  if (sender_handle) xTaskNotifyGive(sender_handle);
  return true; // Accepted by the bounded TX queue, not a delivery receipt.
}
bool send_wire(const std::string &s, uint32_t connection,
               uint32_t audio_epoch = UINT32_MAX, int samples = 0,
               bool synthetic_silence = false, bool greeting = false,
               bool start = false, [[maybe_unused]] uint32_t observation = 0,
               [[maybe_unused]] uint32_t selection = 0) {
  std::lock_guard<std::mutex> lock(tx_io_mutex);
  if (!tx_enabled || connection != connection_epoch || net_down || overflow)
    return false;
#if PIKOO_HAS_CAMERA
  if (voice_exit) return false;
  if (selection &&
      (selection != selection_epoch || muted || stop_request || voice_exit))
    return false;
  if (observation && (observation != observation_allowed || voice_exit || stop_request || muted))
    return false;
#endif
  if (samples && (!uploading || muted || !voice_connected || stop_request || local_wake_test() || audio_epoch != stream_epoch))
    return false;
#if PIKOO_CAMERA_COMPANION
  if (synthetic_silence && (narration == Narration::None || uploading || muted ||
                            !voice_connected || !network_ready()))
    return false;
#else
  (void)synthetic_silence;
#endif
  if (ws && esp_websocket_client_is_connected(ws)) {
    auto started = esp_timer_get_time();
    int sent = esp_websocket_client_send_text(ws, s.data(), s.size(),
                                              pdMS_TO_TICKS(2500));
    auto elapsed = static_cast<uint32_t>(esp_timer_get_time() - started);
    send_last_us = elapsed;
    send_max_us = std::max(send_max_us.load(), elapsed);
    if (sent == int(s.size())) {
      if (start && connection == connection_epoch)
        history.note(now(), "start_sent");
      if (greeting && connection == connection_epoch) history.greeting(now(), false);
      if (samples) {
        ++upload_count;
        uploaded_samples += samples;
      }
      return true;
    }
  }
  if (tx_enabled && connection == connection_epoch) {
    history.finish(now(), start ? "start_send_failed" :
                 greeting ? "greeting_send_failed" : "websocket_send");
    net_down = true;
  }
  return false;
}
void clear_audio(bool notify) {
  std::lock_guard<std::mutex> lock(play_mutex);
  board::silence();
  pikoo::runtime::audio_active = pikoo::runtime::audio_ms = 0;
  tone_request = false;
  tone_complete = false;
  if (!playback.cancel().empty() && notify) playback_activity.mark();
}
void gate_off() {
#if PIKOO_CAMERA_COMPANION
  narration = Narration::None;
#endif
  wake_cancel_diagnostics();
  uploading = false;
  capture_active = false;
  if (audio_ready && !sync_capture()) history.note(now(), "microphone_stop");
  ++stream_epoch;
  wakes.reset();
  if (upload_queue) xQueueReset(upload_queue);
}
// The sender owns client destruction until it publishes the close receipt.
// Session forbids reuse of the globals (and radio teardown) in the meantime.
std::atomic<bool> close_on_sender{false}, radio_stop{false};
[[maybe_unused]] bool graceful_close = false;
std::mutex close_guard;
std::atomic<bool> force_shutdown{false};
int64_t close_started_us = 0;
void release_socket() {
  if (ws) {
#if PIKOO_CAMERA_COMPANION
    const bool can_close = graceful_close && esp_websocket_client_is_connected(ws);
    if (can_close)
      esp_websocket_client_close_with_code(ws, 1000, "", 0, pdMS_TO_TICKS(300));
#endif
    pikoo::abort_tunnel(tls_transport);
    // Shutdown must precede this lock: the sender may be blocked in TLS IO.
    std::lock_guard<std::mutex> lock(tx_io_mutex);
    // destroy joins a running client and skips an already completed stop.
    esp_websocket_client_destroy(ws);
    ws = nullptr;
#if PIKOO_CAMERA_COMPANION
    // A queued TCP FIN/reset can otherwise be discarded by esp_wifi_stop.
    if (can_close && network_ready())
      vTaskDelay(pdMS_TO_TICKS(120));
#endif
  }
  pikoo::release_frame_writer();
  if (websocket_transport) {
    esp_transport_destroy(websocket_transport);
    websocket_transport = nullptr;
  }
  std::lock_guard<std::mutex> closing(close_guard);
  if (tls_transport) {
    esp_transport_destroy(tls_transport);
    tls_transport = nullptr;
  }
  mbedtls_platform_zeroize(headers.data(), headers.size());
  headers.clear();
  transport_stop_max_us = std::max(transport_stop_max_us.load(),
                         uint32_t(esp_timer_get_time() - close_started_us));
}
void end_socket() {
  observe_playback(now(),true);
  cancel_summary();
  {
    std::lock_guard<std::mutex> lock(body_mutex);
    body.cancel();
  }
  const auto stopping_at = esp_timer_get_time();
  tx_enabled = false;
  ws_established = false;
#if PIKOO_HAS_CAMERA
  observation_allowed = 0;
  ++selection_epoch;
#endif
  ++connection_epoch;
  {
    std::lock_guard<std::mutex> lock(tx_mutex);
    control_queue.clear();
  }
  voice_connected = false;
  gate_off();
  governor.release(Governor::Live);
  active = false;
  awake = false;
  continuous_audio = false;
  live_stream.clear(live_stream.epoch + 1);
  clear_audio(false);
  if (!close_on_sender && (ws || tls_transport || websocket_transport)) {
    close_started_us = stopping_at;
#if PIKOO_CAMERA_COMPANION
    graceful_close = network_ready() && !net_down;
    if (sender_handle) {
      force_shutdown = false;
      close_on_sender = true;
      xTaskNotifyGive(sender_handle);
    } else
#endif
      release_socket();
  }
  {
    local_audio_at = 0;
    local_interrupt_gate = local_interrupt_ack = false;
    local_interrupt_quiet = 0;
    backend.end_session();
    agent.flush_context();
    if (!family_ready || muted) family.clear_context();
    else family.standby(now());
    agent.reset();
  }
  ws_established = false;
  net_open_at = 0;
  net_down = false;
  overflow = false;
  {
    std::lock_guard<std::mutex> l(in_mutex);
    incoming.clear();
  }
  {
    std::lock_guard<std::mutex> l(play_mutex);
    playback.reset();
  }
  playback_activity.consume();
}
void socket_event(void *, esp_event_base_t, int32_t id, void *data) {
  auto e = static_cast<esp_websocket_event_data_t *>(data);
  if (!tx_enabled) return;
  // The client serializes events, and end_socket joins it before reuse.
  static bool first_message = false;
  if (id == WEBSOCKET_EVENT_CONNECTED) {
    governor.release(Governor::Live);
    pikoo::set_setup_deadline(tls_transport, 0);
    ws_established = true;
    first_message = true;
    int fd = esp_transport_get_socket(tls_transport), enabled = 1;
    int result =
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &enabled, sizeof(enabled));
    ESP_LOGI("pikoo", "low latency socket configured=%d", result == 0);
    const auto opened = now();
    history.phase(opened, "websocket");
    health.live_rx.beat(opened);
    net_open_at = opened;
    return;
  }
  if (id == WEBSOCKET_EVENT_DISCONNECTED || id == WEBSOCKET_EVENT_CLOSED) {
    ws_established = false;
    voice_connected = false;
    const int status = e ? e->close_status_code : 0;
    if (status) close_code = status;
    history.finish(now(), "remote_close", status);
    net_down = true;
    gate_off();
    board::silence();
    return;
  }
  if (id == WEBSOCKET_EVENT_ERROR) {
    ws_established = false;
    voice_connected = false;
    // The pinned WS client emits ERROR before classifying a failed connect.
    // Its TLS fields may be uninitialised. TLS belongs to our custom tunnel.
    const int http = e ? e->error_handle.esp_ws_handshake_status_code : 0;
    const int proxy = pikoo::tunnel_status(tls_transport);
    const auto fault = pikoo::tunnel_fault(tls_transport);
    const char *reason = pikoo::connection_reason(http, proxy, fault);
    if (!strcmp(reason, "authentication"))
      close_code = 4003;
    else if (!strcmp(reason, "rate_limit"))
      close_code = 429;
    if (tx_enabled) {
      if (proxy) history.note(now(), "proxy_http", proxy);
      if (fault.stage) history.note(now(), fault.stage, fault.code);
      if (http) history.note(now(), "ws_http", http);
      history.finish(now(), reason);
    }
    net_down = true;
    return;
  }
  if (id != WEBSOCKET_EVENT_DATA || !e)
    return;
  health.live_rx.beat(now());
  if (e->op_code == 8 && e->data_len >= 2) {
    close_code = (uint8_t(e->data_ptr[0]) << 8) | uint8_t(e->data_ptr[1]);
    history.finish(now(), "remote_close", close_code);
    return;
  }
  if (e->op_code != 1 && e->op_code != 0)
    return;
  if (e->op_code == 1 && e->payload_offset == 0)
    fragment.clear();
  if (e->data_len < 0 ||
      fragment.size() + e->data_len > pikoo::LiveAgent::MessageLimit) {
    fail_queue(2);
    return;
  }
  fragment.append(e->data_ptr, e->data_len);
  if (e->fin && e->payload_offset + e->data_len == e->payload_len) {
    if (first_message) {
      first_message = false;
      history.note(now(), "first_live_message");
    }
    std::lock_guard<std::mutex> lock(in_mutex);
    if (!tx_enabled) return;
    if (incoming.size() < 32)
      incoming.push_back(std::move(fragment));
    else
      fail_queue(3);
    fragment.clear();
  }
}
void begin(bool replace_socket = true) {
  if (local_wake_test())
    return;
  if (!audio_ready || !audio_enabled) {
    rgb_failure();
    return;
  }
  if (muted || !network_ready() || time(nullptr) < 1700000000) {
    session.state = muted ? State::Muted : State::Offline;
    rgb_failure();
    return;
  }
  if (replace_socket)
    end_socket();
  if (close_on_sender) return;
  if (!agent_ready || agent_config.live.url.empty()) {
    session.state = State::AuthError;
    rgb_failure();
    return;
  }
  close_code = 0;
  if (!governor.acquire(Governor::Live, available_resources())) {
    drop_idle_http = true;
    if (backend_handle) xTaskNotifyGive(backend_handle);
#if PIKOO_HAS_CAMERA
    drop_idle_vision=true;
    if (vision_handle) xTaskNotifyGive(vision_handle);
#endif
    history.finish(now(), "live_resources");
    net_down = true;
    active = true;
    return;
  }
  history.phase(now(), "live_setup");
  session.wake(now());
  active = true;
  awake = true;
  connecting_at = now();
  ++reconnect_count;
  ws_uri = agent_config.live.url;
  headers =
      agent_config.live.api_key.empty()
          ? ""
          : "Authorization: " + agent_config.live.authorization() + "\r\n";
  // The public external-transport API exposes the owned TLS socket, allowing
  // TCP_NODELAY. Otherwise split WS header/payload writes can stall on Nagle.
  tls_transport = pikoo::service_transport(agent_config.network);
  if (!tls_transport) {
    history.finish(now(), "tls_init");
    net_down = true;
    return;
  }
#if PIKOO_CAMERA_COMPANION
  pikoo::set_setup_deadline(tls_transport, round_policy.connect_deadline());
#endif
  esp_transport_set_default_port(tls_transport, 443);
  websocket_transport = esp_transport_ws_init(tls_transport);
  if (!websocket_transport) {
    history.finish(now(), "websocket_transport");
    net_down = true;
    return;
  }
  esp_transport_set_default_port(websocket_transport, 443);
  auto path = pikoo::endpoint(ws_uri, "wss").path;
  esp_transport_ws_config_t transport_config{};
  transport_config.ws_path = path.c_str();
  transport_config.headers = headers.c_str();
  transport_config.propagate_control_frames = true;
  if (esp_transport_ws_set_config(websocket_transport, &transport_config) !=
      ESP_OK) {
    history.finish(now(), "websocket_config");
    net_down = true;
    return;
  }
  esp_websocket_client_config_t cfg{};
  cfg.uri = ws_uri.c_str();
  cfg.headers = headers.c_str();
  cfg.ext_transport = websocket_transport;
  cfg.crt_bundle_attach = esp_crt_bundle_attach;
  cfg.disable_auto_reconnect = true;
  cfg.buffer_size = 8192;
  cfg.task_stack = 12288;
  cfg.task_core_id_set = true;
  cfg.task_core_id = 1;
  cfg.task_prio = 5;
  cfg.network_timeout_ms = 10000;
  cfg.ping_interval_sec = 20;
  ws = esp_websocket_client_init(&cfg);
  if (!ws) {
    history.finish(now(), "websocket_init");
    net_down = true;
    return;
  }
  if (!pikoo::bind_frame_writer(websocket_transport, tls_transport)) {
    history.finish(now(), "frame_writer");
    net_down = true;
    return;
  }
  tx_enabled = true;
  kick_playback();
  if (sender_handle) xTaskNotifyGive(sender_handle);
  const auto registration =
      esp_websocket_register_events(ws, WEBSOCKET_EVENT_ANY, socket_event, nullptr);
  if (registration != ESP_OK) {
    history.note(now(), "ws_event_error", registration);
    history.finish(now(), "websocket_register");
    net_down = true;
    return;
  }
  constexpr auto ram = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
  history.note(now(), "ws_stack_room", heap_caps_get_largest_free_block(ram));
  const auto started = esp_websocket_client_start(ws);
  if (started != ESP_OK) {
    history.note(now(), "ws_start_error", started);
    history.finish(now(), "websocket_start");
    net_down = true;
  }
}
