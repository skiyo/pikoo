#include "pikoo_catalog.hpp"
#include "session_trace.hpp"
#include "task_health.hpp"
#if PIKOO_HAS_VOLUME
#include "volume_extension.hpp"
#endif
#include "agent_http.hpp"
#if PIKOO_HAS_SD
#include "sdmmc.hpp"
#endif
#include "agent_storage.hpp"
#include "agent_tunnel.hpp"
#if PIKOO_HAS_RGB
#include "ws2812.hpp"
#endif
#include "display.hpp"
#include "hardware_profile.hpp"
#if PIKOO_HAS_CAMERA
#include "ov5xxx.hpp"
#include "photo_flow.hpp"
#include "pikoo_vision.hpp"
#endif
#if PIKOO_HAS_BUTTON
#include "button_driver.hpp"
#endif
#if PIKOO_HAS_TOUCH
#include "touch_driver.hpp"
#endif
#if PIKOO_CAMERA_COMPANION
#include "camera_companion.hpp"
#include "boot_journal.hpp"
#endif
#include "board_audio.hpp"
#include "cJSON.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#if PIKOO_HAS_AUDIO
#include "esp_afe_sr_models.h"
#endif
#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_private/periph_ctrl.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_transport_ssl.h"
#include "esp_transport_ws.h"
#include "esp_websocket_client.h"
#include "eye_state.hpp"
#if PIKOO_DRIVER_JD9853
#include "lcd147.hpp"
#endif
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "hal/usb_serial_jtag_ll.h"
#include "lwip/sockets.h"
#include "lwip/tcp.h"
#include "mbedtls/base64.h"
#include "mbedtls/platform_util.h"
#include "nvs_flash.h"
#include "pikoo_backend.hpp"
#include "pikoo_body.hpp"
#include "pikoo_button.hpp"
#include "pikoo_core.hpp"
#include "pikoo_interaction.hpp"
#include "pikoo_plugin.hpp"
#include "pikoo_volume.hpp"
#include "wake_model.hpp"
#include "websocket_tx.hpp"
#if PIKOO_HAS_WIFI
#include "wifi_extension.hpp"
#endif
#include "pikoo_continuous.hpp"
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <deque>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace {
// Diagnostics must never hold up a voice session when the USB reader is absent.
TaskHealth health;
std::atomic<bool> session_started{false};
std::mutex usb_output_mutex;
char *usb_log_buffer = nullptr;
int usb_log_write(const char *format, va_list args) {
  std::unique_lock<std::mutex> lock(usb_output_mutex, std::try_to_lock);
  if (!lock.owns_lock() || !usb_log_buffer)
    return 0;
  int size = vsnprintf(usb_log_buffer, 4096, format, args);
  if (size <= 0)
    return size;
  return usb_serial_jtag_write_bytes(usb_log_buffer, std::min(size, 4095), 0);
}
void usb_body_reply(const std::string &result) {
  const auto wire = "PIKOO_BODY_RESULT " + result + "\n";
  std::lock_guard<std::mutex> lock(usb_output_mutex);
  usb_serial_jtag_write_bytes(wire.data(), wire.size(), pdMS_TO_TICKS(100));
}
using State = pikoo::Session::State;
pikoo::Playback playback;
pikoo::Session session;
pikoo::Interaction interaction;
pikoo::ContinuousStream live_stream;
bool agent_ready = false, family_ready = false;
uint64_t local_audio_at = 0;
bool local_interrupt_gate = false;
bool local_interrupt_ack = false;
size_t local_interrupt_quiet = 0;
pikoo::AgentConfig agent_config;
// With unreadable storage, memory tools are hidden. Permit only an
// ephemeral conversation in RAM, even after the user stages a USB recovery.
pikoo::FamilyStore family([](const std::string &value) {
  return !family_ready || pikoo::write_family_snapshot(value);
});
std::atomic<bool> continuous_audio{false};
std::atomic<bool> voice_connected{false};
std::mutex play_mutex, in_mutex, out_mutex, tx_mutex, tx_io_mutex;
std::deque<std::string> incoming, outgoing;
struct ControlMessage {
  uint32_t connection;
  std::string json;
  bool greeting = false;
};
std::deque<ControlMessage> control_queue;
bool greeting_control = false; // session task only
std::atomic<bool> tx_enabled{false};
std::atomic<uint32_t> connection_epoch{0};
std::atomic<bool> tx_hold_requested{false};
std::atomic<uint32_t> session_steps{0}, tx_holds{0};
std::atomic<bool> uploading{false}, awake{false}, muted{false},
    stop_request{false}, cancel_request{false},
    net_open{false}, net_down{false}, overflow{false}, tone_request{false},
    tone_complete{false}, diagnostic_tone{false}, display_ready{false},
    config_ready{false}, finish_request{false};
std::atomic<bool> audio_ready{false}, wake_ready{false}, button_ready{false},
    touch_ready{false}, rgb_ready{false}, audio_enabled{PIKOO_HAS_AUDIO},
    wake_enabled{PIKOO_HAS_WAKE}, display_enabled{PIKOO_HAS_DISPLAY},
    touch_enabled{PIKOO_HAS_TOUCH}, button_enabled{PIKOO_HAS_BUTTON},
    rgb_enabled{PIKOO_HAS_RGB};
std::atomic<bool> capture_active{false}, network_lost{false};
std::atomic<bool> wifi_enabled{PIKOO_HAS_WIFI}, wifi_driver_ready{false},
    volume_enabled{PIKOO_HAS_VOLUME};
#if PIKOO_CAMERA_COMPANION
using RoundPhase = pikoo::camera_companion::Phase;
using RoundPrompt = pikoo::camera_companion::Prompt;
using pikoo::camera_companion::PromptMask;
using RoundAction = pikoo::camera_companion::Action;
BootJournal journal;
pikoo::camera_companion::Policy round_policy;
std::atomic<bool> round_network{false};
std::atomic<bool> camera_key_ready{false}, conversation_key_ready{false};
std::atomic<bool> voice_exit{false}, keys_block_send{false};
std::atomic<const char *> last_key_action{"none"};
std::atomic<uint64_t> camera_hint_until{0};
// Live needs a clock even before opening the microphone. Only generated
// zero frames are permitted during greetings, farewells and photo answers.
enum class Narration { None, Greeting, Farewell, Photo };
std::atomic<Narration> narration{Narration::None};
std::atomic<uint32_t> live_greetings{0}, live_farewells{0};
uint64_t narration_at = 0;
#if !PIKOO_HAS_CAMERA
std::atomic<bool> photo_press{false};
#endif
std::atomic<uint32_t> prompt_request{0}, prompt_complete{0}, prompt_played{0};
std::array<std::atomic<uint32_t>, unsigned(RoundPrompt::End) + 1> prompts_played{};

void request_prompt(RoundPrompt prompt) {
  const auto previous = prompt_request.load();
  prompt_request = ((previous & ~PromptMask) + PromptMask + 1) | unsigned(prompt);
}
bool prompt_pending() {
  const auto request = prompt_request.load();
  return (request & PromptMask) && request != prompt_complete.load();
}
#endif
bool network_ready() {
#if PIKOO_HAS_WIFI
  return wifi_enabled && pikoo::wifi::connected();
#else
  return false;
#endif
}
using pikoo::PluginState;
std::atomic<bool> camera_enabled{PIKOO_HAS_CAMERA};
enum class Health { Unprobed, Ready, Missing, Fault, Disabled, Recovering };
const char *health_name(Health h) {
  constexpr const char *names[] = {"not_probed", "ready", "missing", "fault", "disabled", "recovering"};
  return names[unsigned(h)];
}
std::atomic<Health> panel_health{Health::Unprobed};
std::atomic<bool> module_seen{false};
#if PIKOO_DRIVER_JD9853
void display_fault() {
  panel_health = Health::Fault;
  display_ready = false;
  module_seen = false;
  touch_ready = false;
  board::display_enable(false);
}
#endif
#if PIKOO_HAS_CAMERA
using pikoo::camera_companion::PhotoAction;
using pikoo::camera_companion::PhotoStage;
pikoo::camera_companion::PhotoFlow photo_flow;
struct PhotoDisplay {
  PhotoStage stage = PhotoStage::Idle;
  uint32_t photo = 0;
  std::shared_ptr<const pikoo::camera::Image> image;
  const char *message = "";
  std::string answer;
  uint32_t revision = 0;
  uint64_t shown = 0, deadline = 0;
  uint32_t rendered = 0;
};
struct PhotoEvent { PhotoAction action; uint32_t revision; };
std::mutex photo_mutex;
PhotoDisplay photo_display;
std::deque<PhotoEvent> photo_events;
std::atomic<bool> camera_worker{false}, camera_preview{false};
std::atomic<uint32_t> photo_sends{0};
std::atomic<uint64_t> preview_frame_at{0};
std::atomic<int> photo_http_status{0};
std::atomic<uint64_t> photo_shutter{0};
std::atomic<uint32_t> photo_silence_frames{0};
std::string photo_question;
uint64_t photo_speech_at = 0;
uint32_t photo_session = 1;
bool photo_cold_start = false;
PhotoDisplay photo_snapshot() {
  std::lock_guard<std::mutex> lock(photo_mutex);
  return photo_display;
}
bool preview_ready(uint64_t at) {
  const auto frame = preview_frame_at.load();
  return camera_preview && frame && at >= frame && at - frame < 1000;
}
void publish_photo(std::shared_ptr<const pikoo::camera::Image> image = {},
                   const char *message = "", std::string answer = {}) {
  std::lock_guard<std::mutex> lock(photo_mutex);
  camera_preview = false;
  preview_frame_at = 0;
  photo_display = {photo_flow.stage(), photo_flow.photo(), std::move(image),
                   message, std::move(answer), photo_display.revision + 1,
                   0, photo_flow.deadline()};
  photo_events.clear();
}
void local_photo_action(PhotoAction action, uint32_t revision) {
  std::lock_guard<std::mutex> lock(photo_mutex);
  if (action != PhotoAction::None && revision == photo_display.revision &&
      photo_events.size() < 4)
    photo_events.push_back({action, revision});
}
bool speak_photo_on_ready();
void reset_photo();
#endif
PluginState readiness(bool ready) {
  return ready ? PluginState::Ready : PluginState::Unavailable;
}
const pikoo::Plugin volume_plugin{
    "volume", bool(PIKOO_HAS_VOLUME), volume_enabled,
    [] { return readiness(audio_ready); }, [] { return audio_enabled.load(); }};
std::mutex capture_policy_mutex;
std::atomic<uint64_t> quiet_until{0};
std::atomic<bool> local_tone_active{false};

bool local_wake_capture() {
  if (local_tone_active || diagnostic_tone || uint64_t(esp_timer_get_time() / 1000) < quiet_until)
    return false;
  if (!audio_enabled || muted || !wake_ready || !wake_enabled)
    return false;
#if PIKOO_CAMERA_COMPANION
  return round_policy.phase() == RoundPhase::Standby && !prompt_pending();
#else
  return !awake;
#endif
}

bool sync_capture() {
  std::lock_guard<std::mutex> lock(capture_policy_mutex);
  if (audio_ready) {
#if PIKOO_CAMERA_COMPANION
    const auto mode = pikoo::camera_companion::microphone(
        round_policy.phase(), muted || !audio_enabled, wake_ready && wake_enabled,
        capture_active && network_ready());
    return board::capture_enabled(mode != pikoo::camera_companion::Microphone::Off);
#else
    return board::capture_enabled(
        audio_enabled && !muted &&
        ((wake_enabled && wake_ready) || (capture_active && network_ready())));
#endif
  }
  return false;
}
std::atomic<int> close_code{0}, overflow_reason{0};
std::atomic<uint32_t> send_max_us{0}, send_last_us{0};
std::atomic<uint32_t> transport_stop_max_us{0};
std::atomic<uint32_t> resample_max_us{0}, receive_max_us{0};
std::atomic<uint32_t> playback_gaps{0}, playback_gap_max_us{0};
using pikoo::diagnostic::Source;
using pikoo::diagnostic::Wake;
pikoo::diagnostic::Trace history;
pikoo::diagnostic::Inbox wakes;
uint64_t now();
void fail_queue(int reason) {
  history.finish(now(), reason == 6 ? "speaker_write" : reason == 4 ?
                 "audio_format" : reason == 9 ? "control_queue" : "queue_overflow");
  history.note(now(), "queue", reason);
  overflow_reason = reason;
  overflow = true;
}
std::atomic<uint64_t> speech_at{0};
std::atomic<uint64_t> display_pause_until{0};
#if PIKOO_CAMERA_COMPANION
std::atomic<uint64_t> camera_button_feedback_until{0};
#endif
std::atomic<uint32_t> stream_epoch{0};
// 40 ms of PCM plus Base64/JSON fits inside one 4096-byte TLS record.
// A lost TCP segment can take 1.5 s to retransmit with this IDF's defaults.
// Bound recovery to 3.2 s; cancellation/epoch changes still discard everything.
constexpr size_t upload_samples = 640;
constexpr unsigned upload_slots = 80;
static_assert(4 * ((upload_samples * 2 + 2) / 3) + 512 < 4096);
struct Upload {
  uint32_t epoch;
  int count;
  int16_t pcm[upload_samples];
};
QueueHandle_t upload_queue;
// Standby has no speaker playback. Preserve the microphone waveform for the
// model's own microfrontend instead of passing it through conversational AEC.
struct LocalWakeAudio {
  uint32_t epoch, sequence;
  uint16_t count;
  int16_t pcm[512];
};
QueueHandle_t wake_queue;
std::atomic<uint32_t> wake_dropped{0};
// Explicit USB evaluation only. Reboot/default and automatic expiry restore
// ordinary behavior; enabling this never opens a cloud voice session.
std::atomic<uint64_t> wake_test_until_ms{0};
esp_websocket_client_handle_t ws = nullptr;
esp_transport_handle_t tls_transport = nullptr, websocket_transport = nullptr;
std::string ws_uri, headers, fragment;
std::string device_id;
uint64_t next_retry = 0, connecting_at = 0;
unsigned retries = 0;
std::atomic<uint32_t> serial{0};
bool active = false;
std::atomic<State> visual_state{State::Idle};
std::atomic<uint32_t> upload_count{0}, reconnect_count{0};
std::atomic<uint32_t> received_audio_count{0};
std::atomic<uint32_t> captured_samples{0}, processed_samples{0},
    uploaded_samples{0};
std::atomic<float> processed_level{0};
uint32_t boot_id;
TaskHandle_t capture_handle = nullptr, process_handle = nullptr,
             playback_handle = nullptr, sender_handle = nullptr,
             backend_handle = nullptr;
#if PIKOO_HAS_AUDIO
const esp_afe_sr_iface_t *afe;
esp_afe_sr_data_t *afe_data;
#endif
uint64_t now() { return esp_timer_get_time() / 1000; }
void cancel_backend();
void rgb_failure() {
#if PIKOO_HAS_RGB
  board::rgb::notify(board::rgb::Feedback::Failure, now());
#endif
}
void enqueue_backend(const std::string &, const std::string &, uint64_t);
bool enqueue_control(std::string json);
void play_local_audio(const std::string &b64);
void clear_audio(bool notify);
void start_listening() {
#if PIKOO_CAMERA_COMPANION
  narration = Narration::None;
  round_policy.listen(now());
#endif
  capture_active = network_ready() && audio_enabled && !muted && voice_connected;
  if (!capture_active || !sync_capture() || !board::microphone_active() ||
      !capture_active || muted || !voice_connected || net_down || stop_request) {
    uploading = capture_active = false;
    history.finish(now(), muted ? "muted" : !network_ready() ? "wifi_lost" : "microphone_start");
    session.state = State::Offline;
    net_down = true;
    return;
  }
  history.phase(now(), "chat");
  uploading = true;
  session.state = State::Listening;
}
pikoo::LiveAgent
    agent(family, {enqueue_control,
                   [](unsigned rate) {
                     {
                       std::lock_guard<std::mutex> lock(play_mutex);
                       if (!playback.set_sample_rate(rate)) {
                         fail_queue(4);
                         return;
                       }
                     }
                     live_stream.ready("local", connection_epoch.load());
                     continuous_audio = true;
                     session.voice_ready(now());
                     voice_connected = true;
                     interaction.greeting_sent();
#if PIKOO_CAMERA_COMPANION
                     switch (round_policy.live_ready(now())) {
                     case RoundAction::Offline:
                       history.finish(now(), "connect_timeout");
                       net_down = true;
                       break;
                     case RoundAction::PlayConnected:
                       session.state = State::Speaking;
                       history.phase(now(), "connected_cue");
                       request_prompt(RoundPrompt::Connected);
                       break;
                     case RoundAction::Listen:
#if PIKOO_HAS_CAMERA
                       if (speak_photo_on_ready())
                         break;
#endif
                       start_listening();
                       break;
                     default:
                       break;
                     }
#else
                     start_listening();
#endif
                   },
                   play_local_audio,
                   [](int code) {
                     ESP_LOGW("pikoo", "edge transport failed code=%d", code);
                     history.finish(now(), greeting_control ? "greeting_enqueue_failed" :
                                    code == 4003 ? "authentication" :
                                    code == 429 ? "rate_limit" : "live_protocol", code);
                     close_code = code;
                     net_down = true;
                   },
                   [](const char *type) {
#ifdef PIKOO_AGENT_TRACE
                     ESP_LOGI("pikoo", "edge event=%s", type);
#else
                     if (!strcmp(type, "edge.tool.ok") ||
                         !strcmp(type, "edge.tool.error") ||
                         !strncmp(type, "edge.interrupt", 14) ||
                         !strncmp(type, "edge.delegation", 15) ||
                         !strcmp(type, "edge.decision.received") ||
                         !strncmp(type, "edge.body", 9))
                       ESP_LOGI("pikoo", "edge event=%s", type);
#endif
                   },
                   [] {
                     local_interrupt_gate = true;
                     local_interrupt_ack = false;
                     local_interrupt_quiet = 0;
                     local_audio_at = 0;
                     clear_audio(false);
                     // This is one continuous stream: reuse its ID after
                     // discarding the old generation. cancel() alone
                     // permanently rejects that ID.
                     std::lock_guard<std::mutex> lock(play_mutex);
                     playback.reset();
                   },
                   [] { local_interrupt_ack = true; },
                   [] {
                     // The first post-instruction speech on the session
                     // timeline can resume without waiting for a pause and
                     // swallowing its opening words.
                     local_interrupt_gate = false;
                     local_interrupt_quiet = 0;
                   },
                   enqueue_backend, cancel_backend});
std::mutex backend_mutex;
std::deque<pikoo::HttpRequest> backend_requests;
std::deque<pikoo::HttpResult> backend_results;
std::atomic<uint64_t> backend_token{0};
std::atomic<uint64_t> backend_scope{0};
#if PIKOO_HAS_CAMERA
std::atomic<uint64_t> vision_token{0}, vision_scope{0};
struct VisionTicket {
  uint32_t session = 0, photo = 0, request = 0;
};
struct VisionRequest { VisionTicket ticket; pikoo::HttpRequest http; };
struct VisionResult { VisionTicket ticket; pikoo::HttpResult http; };
std::optional<VisionRequest> vision_pending;
std::optional<VisionResult> vision_completed;
#endif
std::atomic<size_t> playback_peak_samples{0};
std::atomic<size_t> upload_peak_frames{0};
pikoo::BackendAgent backend(
    family,
    [](pikoo::HttpRequest request) {
      backend_token = request.token;
      backend_scope = request.scope;
      std::lock_guard<std::mutex> lock(backend_mutex);
      backend_requests.clear();
      backend_requests.push_back(std::move(request));
    },
    [](const std::string &id, const std::string &result) {
      if (id.rfind("usb-agent-", 0) == 0) {
        auto o = pikoo::object();
        cJSON_AddStringToObject(o.get(), "answer", result.c_str());
        printf("PIKOO_AGENT_REPLY %s\n", pikoo::json(o.get()).c_str());
      } else if (id.rfind("usb-body-probe-", 0) == 0) {
        auto o = pikoo::object();
        cJSON_AddStringToObject(o.get(), "probe_result", result.c_str());
        ESP_LOGI("body", "%s", pikoo::json(o.get()).c_str());
      } else
        agent.result(id, result);
    },
    [](const std::string &, const std::string &result) {
      agent.body_progress(result);
    });
void gate_off();
void mute_capture() {
  [[maybe_unused]] const bool changed = !muted.exchange(true);
  gate_off();
#if PIKOO_HAS_RGB
  if (changed && !board::microphone_active())
    board::rgb::notify(board::rgb::Feedback::Mute, now());
#endif
}
std::atomic<bool> screen_sleep{false};
std::atomic<unsigned> idle_percent{100};
std::mutex body_mutex;
pikoo::Body body(
    [](int db) {
      auto e = board::set_volume(db);
      return pikoo::Body::Applied{e == ESP_OK, board::volume_saved(),
                                  board::volume_db()};
    },
    [](int percent) {
      auto e = board::set_brightness(percent);
      return pikoo::Body::Applied{e == ESP_OK, board::brightness_saved(),
                                  board::brightness()};
    },
    [](const std::string &action) {
      board::silence();
      if (action == "stop_speaking")
        cancel_request = true;
      else if (action == "sleep") {
        gate_off();
        finish_request = true;
        stop_request = true;
      } else if (action == "mute_microphone") {
        mute_capture();
        stop_request = true;
      }
      return true;
    });
std::mutex body_queue_mutex;
struct BodyRequest {
  std::string name, args, id;
};
std::deque<BodyRequest> body_queue;
void queue_body(std::string name, std::string args, std::string id = {}) {
  std::lock_guard<std::mutex> lock(body_queue_mutex);
  if (body_queue.size() < 16)
    body_queue.push_back({std::move(name), std::move(args), std::move(id)});
  else
    ESP_LOGW("body", "queue_full");
}
std::string execute_body(const std::string &id, const std::string &name,
                         const std::string &args, uint64_t at) {
  std::lock_guard<std::mutex> lock(body_mutex);
  static const char *states[] = {"idle",     "connecting", "listening",
                                 "speaking", "thinking",   "muted",
                                 "offline",  "occupied",   "auth_error"};
  auto index = static_cast<unsigned>(visual_state.load());
  body.context(muted, index < 9 ? states[index] : "unknown");
  const auto started = esp_timer_get_time();
  const auto request = pikoo::parse(args);
  const auto action = pikoo::text(request.get(), "action");
  const bool session_action = action == "sleep" || action == "stop_speaking" ||
                              action == "mute_microphone";
  if ((name == "body_set_audio" &&
       (volume_plugin.state() != PluginState::Ready)) ||
      (name == "body_set_display" && (!display_enabled || !display_ready)) ||
      (name == "body_perform" && session_action && (!audio_enabled || !audio_ready)) ||
      (name == "body_perform" && !session_action &&
       !(PIKOO_VIEW_EYES && display_enabled && display_ready)))
    return R"({"ok":false,"error":"capability_unavailable"})";
  auto result = pikoo::parse(body.call(id, name, args, at));
  if(volume_plugin.state()!=PluginState::Ready) {
    cJSON_DeleteItemFromObject(result.get(),"gain_db");
    cJSON_DeleteItemFromObject(result.get(),"volume_percent");
  }
  if(!display_enabled || !display_ready)
    cJSON_DeleteItemFromObject(result.get(),"brightness_percent");
  if(!PIKOO_VIEW_EYES || !display_ready || !display_enabled) {
    cJSON_DeleteItemFromObject(result.get(),"expression");
    cJSON_DeleteItemFromObject(result.get(),"gaze");
  }
  cJSON_AddNumberToObject(result.get(), "execution_us",
                          esp_timer_get_time() - started);
  return pikoo::json(result.get());
}
void cancel_backend() {
  // Cancelling unexecuted inference does not undo an already applied pose.
  backend.cancel();
  backend_token = backend.token();
  backend_scope = backend.scope();
  std::lock_guard<std::mutex> lock(backend_mutex);
  backend_requests.clear();
  backend_results.clear();
}
void enqueue_backend(const std::string &id, const std::string &history,
                     uint64_t at) {
  ESP_LOGI("body_trace", "delegation dispatched context_bytes=%u",
           unsigned(history.size()));
  if (!backend_handle) {
    agent.result(id, "Reasoning service unavailable. No action was taken.");
    return;
  }
  backend.start(id, history, at);
}
void backend_task(void *) {
  while (true) {
    pikoo::HttpRequest request;
    bool have = false;
#if PIKOO_HAS_CAMERA
    VisionTicket ticket;
#endif
    {
      std::lock_guard<std::mutex> lock(backend_mutex);
#if PIKOO_HAS_CAMERA
      if (vision_pending) {
        ticket = vision_pending->ticket;
        request = std::move(vision_pending->http);
        vision_pending.reset();
        have = true;
      } else
#endif
      if (!backend_requests.empty()) {
        request = std::move(backend_requests.front());
        backend_requests.pop_front();
        have = true;
      }
    }
    if (have) {
#if PIKOO_HAS_CAMERA
      if (!request.retry_transport) {
        auto result = pikoo::service_request(request, agent_config.network,
                                             vision_token, vision_scope);
        mbedtls_platform_zeroize(request.authorization.data(),
                                 request.authorization.size());
        mbedtls_platform_zeroize(request.body.data(), request.body.size());
        std::lock_guard<std::mutex> lock(backend_mutex);
        if (vision_token == result.token)
          vision_completed = VisionResult{ticket, std::move(result)};
        continue;
      }
#endif
      const auto started = now();
      auto result = pikoo::service_request(request, agent_config.network,
                                           backend_token, backend_scope);
      ESP_LOGI("pikoo",
               "backend http_status=%d duration_ms=%llu internal_min=%u "
               "largest=%u cancelled=%d",
               result.status, (unsigned long long)(now() - started),
               unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)),
               unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)),
               int(backend_token != request.token));
      mbedtls_platform_zeroize(request.authorization.data(),
                               request.authorization.size());
      std::lock_guard<std::mutex> lock(backend_mutex);
      if (backend_results.size() < 2)
        backend_results.push_back(std::move(result));
    } else {
      pikoo::service_request_idle(backend_scope);
      vTaskDelay(pdMS_TO_TICKS(10));
    }
  }
}
bool local_wake_test() { return now() < wake_test_until_ms.load(); }
void post_wake(Wake wake) {
  if (!muted && !local_wake_test() && wake.epoch == stream_epoch)
    wakes.post(wake);
}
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
  control_queue.push_back({connection_epoch.load(), std::move(s), greeting_control});
  return true; // Accepted by the bounded TX queue, not a delivery receipt.
}
bool send_wire(const std::string &s, uint32_t connection,
               uint32_t audio_epoch = UINT32_MAX, int samples = 0,
               bool synthetic_silence = false, bool greeting = false) {
  std::lock_guard<std::mutex> lock(tx_io_mutex);
  if (!tx_enabled || connection != connection_epoch || net_down)
    return false;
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
      if (greeting && connection == connection_epoch) history.greeting(now(), false);
      if (samples) {
        ++upload_count;
        uploaded_samples += samples;
      }
      return true;
    }
  }
  if (tx_enabled && connection == connection_epoch) {
    history.finish(now(), greeting ? "greeting_send_failed" : "websocket_send");
    net_down = true;
  }
  return false;
}
void receipt(const char *type, const std::string &id) {
  std::lock_guard<std::mutex> lock(out_mutex);
  auto o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", type);
  cJSON_AddStringToObject(o, "responseId", id.c_str());
  if (outgoing.size() < 64)
    outgoing.push_back(stringify(o));
  else
    fail_queue(1);
}
void clear_audio(bool notify) {
  std::lock_guard<std::mutex> lock(play_mutex);
  board::silence();
  tone_request = false;
  tone_complete = false;
  for (auto &id : playback.cancel())
    if (notify)
      receipt("playback.cancelled", id);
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
void end_socket() {
  {
    std::lock_guard<std::mutex> lock(body_mutex);
    body.cancel();
  }
  const auto stopping_at = esp_timer_get_time();
  tx_enabled = false;
  ++connection_epoch;
  {
    std::lock_guard<std::mutex> lock(tx_mutex);
    control_queue.clear();
  }
  voice_connected = false;
  gate_off();
  active = false;
  awake = false;
  continuous_audio = false;
  live_stream.clear(live_stream.epoch + 1);
  clear_audio(false);
  if (ws) {
    // close(timeout) sends its CLOSE frame with portMAX_DELAY in the pinned
    // client. Wake blocked socket IO first, then join before freeing anything.
    pikoo::abort_tunnel(tls_transport);
    // Shutdown must precede this lock: the sender may be blocked in TLS IO.
    std::lock_guard<std::mutex> lock(tx_io_mutex);
    esp_websocket_client_stop(ws);
    esp_websocket_client_destroy(ws);
    ws = nullptr;
  }
  pikoo::release_frame_writer();
  if (websocket_transport) {
    esp_transport_destroy(websocket_transport);
    websocket_transport = nullptr;
  }
  if (tls_transport) {
    esp_transport_destroy(tls_transport);
    tls_transport = nullptr;
  }
  mbedtls_platform_zeroize(headers.data(), headers.size());
  headers.clear();
  {
    local_audio_at = 0;
    local_interrupt_gate = local_interrupt_ack = false;
    local_interrupt_quiet = 0;
    backend.end_session();
    agent.flush_context();
    if (!family_ready) family.clear_context();
    agent.reset();
  }
  net_open = false;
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
  {
    std::lock_guard<std::mutex> l(out_mutex);
    outgoing.clear();
  }
  transport_stop_max_us =
      std::max(transport_stop_max_us.load(),
               uint32_t(esp_timer_get_time() - stopping_at));
}
void socket_event(void *, esp_event_base_t, int32_t id, void *data) {
  auto e = static_cast<esp_websocket_event_data_t *>(data);
  if (id == WEBSOCKET_EVENT_CONNECTED) {
    int fd = esp_transport_get_socket(tls_transport), enabled = 1;
    int result =
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &enabled, sizeof(enabled));
    ESP_LOGI("pikoo", "low latency socket configured=%d", result == 0);
    history.phase(now(), "websocket");
    health.live_rx.beat(now());
    net_open = true;
    return;
  }
  if (id == WEBSOCKET_EVENT_DISCONNECTED || id == WEBSOCKET_EVENT_CLOSED) {
    voice_connected = false;
    if (e && e->close_status_code)
      close_code = e->close_status_code;
    if (tx_enabled) history.finish(now(), "remote_close", close_code);
    net_down = true;
    gate_off();
    board::silence();
    return;
  }
  if (id == WEBSOCKET_EVENT_ERROR) {
    voice_connected = false;
    if (e) {
      int status = e->error_handle.esp_ws_handshake_status_code;
      const int proxy_status = pikoo::tunnel_status(tls_transport);
      if (status == 401 || status == 403 || proxy_status == 403 ||
          proxy_status == 407)
        close_code = 4003;
      else if (status == 429)
        close_code = 429;
    }
    if (tx_enabled)
      history.finish(now(), close_code == 4003 ? "authentication" :
                     close_code == 429 ? "rate_limit" :
                     e && (e->error_handle.esp_tls_stack_err || e->error_handle.esp_tls_cert_verify_flags)
                       ? "tls_error" : "websocket_error", close_code);
    net_down = true;
    return;
  }
  if (id != WEBSOCKET_EVENT_DATA || !e)
    return;
  health.live_rx.beat(now());
  if (e->op_code == 8 && e->data_len >= 2) {
    close_code = (uint8_t(e->data_ptr[0]) << 8) | uint8_t(e->data_ptr[1]);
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
    std::lock_guard<std::mutex> lock(in_mutex);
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
  if (!agent_ready || agent_config.live.url.empty()) {
    session.state = State::AuthError;
    rgb_failure();
    return;
  }
  close_code = 0;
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
  if (esp_websocket_register_events(ws, WEBSOCKET_EVENT_ANY, socket_event, nullptr) != ESP_OK ||
      esp_websocket_client_start(ws) != ESP_OK) {
    history.finish(now(), "websocket_start");
    net_down = true;
  }
}
void play_local_audio(const std::string &b64) {
#if PIKOO_CAMERA_COMPANION
  const bool early = round_policy.phase() == RoundPhase::Connected;
#endif
  if (!session.ready || !active || muted || b64.size() > 60 * 1024)
    return;
  std::vector<int16_t> pcm((b64.size() * 3 / 4 + 4) / 2);
  size_t bytes = 0;
  if (mbedtls_base64_decode(reinterpret_cast<unsigned char *>(pcm.data()),
                            pcm.size() * 2, &bytes,
                            reinterpret_cast<const unsigned char *>(b64.data()),
                            b64.size()) != 0 ||
      bytes % 2) {
    fail_queue(4);
    return;
  }
  const bool voiced =
      std::any_of(pcm.begin(), pcm.begin() + bytes / 2,
                  [](int16_t sample) { return sample > 100 || sample < -100; });
  if (local_interrupt_gate) {
    // Acknowledgment alone does not delimit played audio. Drop the old tail
    // until the continuous stream also has a short quiet interval.
    local_interrupt_quiet = voiced ? 0 : local_interrupt_quiet + bytes / 2;
    if (local_interrupt_ack &&
        local_interrupt_quiet >= agent_config.audio_rate * 120 / 1000)
      local_interrupt_gate = false;
    return;
  }
  const auto at = now();
  ++received_audio_count;
#if PIKOO_CAMERA_COMPANION
  // Continuous Live output includes silence. Keep brief pauses within the
  // answer, then let the playback queue and DAC drain before opening the mic.
  if ((early || narration != Narration::None) && !voiced &&
      (!local_audio_at || at >= local_audio_at + 200))
    return;
#endif
  std::lock_guard<std::mutex> lock(play_mutex);
#if PIKOO_CAMERA_COMPANION
  if (early && playback.queued() + bytes / 2 > agent_config.audio_rate * 2u) {
    history.finish(at, "early_audio_full");
    fail_queue(5);
    return;
  }
#endif
  if (!playback.append(live_stream.id, pcm.data(), bytes / 2)) {
    fail_queue(5);
    return;
  }
#if PIKOO_CAMERA_COMPANION
  if (voiced && narration != Narration::None && !local_audio_at) {
    if (narration == Narration::Greeting) {
      round_policy.first_speech(at);
      history.greeting(at, true);
      ++live_greetings;
    }
    else if (narration == Narration::Farewell)
      ++live_farewells;
  }
#endif
  if (voiced)
    local_audio_at = at;
  playback_peak_samples =
      std::max(playback_peak_samples.load(), playback.queued());
}
#if PIKOO_CAMERA_COMPANION && PIKOO_HAS_AUDIO
struct PromptClip {
  const uint8_t *start, *end;
};

bool play_round_clip(PromptClip clip, uint32_t request, uint32_t generation) {
  for (auto frame = clip.start; frame < clip.end;) {
    if (prompt_request != request || !audio_enabled)
      return false;
    const auto samples = std::min<size_t>((clip.end - frame) / 2, 160);
    if (!samples)
      return false;
    int16_t pcm[160];
    std::memcpy(pcm, frame, samples * sizeof(int16_t));
    if (!board::play(pcm, samples, generation))
      return false;
    frame += samples * sizeof(int16_t);
  }
  return true;
}

void play_round_prompt(uint32_t request) {
  extern const uint8_t ringback_start[] asm("_binary_round_ringback_pcm_start");
  extern const uint8_t ringback_end[] asm("_binary_round_ringback_pcm_end");
  extern const uint8_t connected_start[] asm("_binary_round_connected_pcm_start");
  extern const uint8_t connected_end[] asm("_binary_round_connected_pcm_end");
  const PromptClip clips[]{
      {nullptr, nullptr}, {ringback_start, ringback_end},
      {connected_start, connected_end}};

  const auto index = request & PromptMask;
  const auto generation = board::generation();
  bool played = false;
  if (index < std::size(clips)) {
    played = play_round_clip(clips[index], request, generation);
  } else {
    const bool shutter = index == unsigned(RoundPrompt::Shutter);
    const bool failure = index == unsigned(RoundPrompt::Failure);
    int16_t samples[160];
    const int blocks = failure ? 32 : shutter ? 6 : 15;
    played = true;
    for (int block = 0; block < blocks && played; ++block) {
      for (int i = 0; i < 160; ++i) {
        const float t = (block * 160 + i) / 16000.f;
        const float phase = failure ? (block < 16 ? 440.f : 290.f) * t :
                            shutter ? 1450*t - 7100*t*t : 620*t - 960*t*t;
        if (failure && block >= 13 && block < 18) {
          samples[i] = 0;
          continue;
        }
        samples[i] = 1150 * std::sin(M_PI * t / (blocks * .01f)) *
                     std::sin(2 * M_PI * phase);
      }
      played = prompt_request == request && audio_enabled &&
               board::play(samples, 160, generation);
    }
  }
  board::drain();
  if (played && board::generation() == generation && prompt_request == request) {
    ++prompts_played[index];
    prompt_played = request;
  } else if (prompt_request == request && index == unsigned(RoundPrompt::Connected)) {
    history.finish(now(), "cue_failed");
  }
  quiet_until = now() + 500;
  prompt_complete = request;
}
#endif
[[maybe_unused]] void playback_task(void *) {
  pikoo::Resampler converter;
  uint32_t current = UINT32_MAX;
  std::string response;
  int64_t last_block = 0;
  unsigned logged_gaps = 0;
  struct Pending {
    std::string id;
    size_t samples;
    uint32_t epoch;
    uint64_t due;
  };
  std::deque<Pending> pending;
  while (true) {
    health.playback.beat(now());
    if (tone_request.exchange(false)) {
      std::vector<int16_t> tone(1280);
      for (int i = 0; i < 1280; i++)
        tone[i] = 1800 * std::sin(2 * M_PI * 660 * i / 16000);
      auto epoch = board::generation();
      if (board::play(tone.data(), 1280, epoch)) {
        board::drain();
        if (epoch == board::generation())
          tone_complete = true;
      }
    }
    if (diagnostic_tone.exchange(false)) {
      local_tone_active = true;
      std::vector<int16_t> tone(2880);
      auto epoch = board::generation();
      for (int frequency : {700, 1000}) {
        for (int i = 0; i < 2880; i++)
          tone[i] = 1800 *
                    std::min(1.f, std::min(i / 160.f, (2879 - i) / 160.f)) *
                    std::sin(2 * M_PI * frequency * i / 16000);
        if (!board::play(tone.data(), 2880, epoch))
          break;
        board::drain();
        vTaskDelay(pdMS_TO_TICKS(100));
      }
      board::silence();
      quiet_until = now() + 500;
      local_tone_active = false;
      ESP_LOGI("diag",
               "short tone finished; mic_peak=%.5f ref_peak=%.5f "
               "playback_stack_free=%u; human sound/heat check required",
               board::microphone_peak(), board::reference_peak(),
               unsigned(uxTaskGetStackHighWaterMark(nullptr)));
    }
#if PIKOO_CAMERA_COMPANION && PIKOO_HAS_AUDIO
    const auto request = prompt_request.load();
    if ((request & PromptMask) && request != prompt_complete.load())
      play_round_prompt(request);
#endif
    const bool keep_output_ready = awake.load() && !muted.load();
    if (keep_output_ready)
      board::prepare_playback(board::generation());
    board::playback_idle(keep_output_ready);
    pikoo::Playback::Chunk chunk;
    bool have = false, started = false;
    size_t prefetched = 0;
    {
      std::lock_guard<std::mutex> lock(play_mutex);
      prefetched = playback.queued();
#if PIKOO_CAMERA_COMPANION
      // Hold early Live speech behind the *complete* local cue. Reuse the
      // bounded playback queue and its existing session cancellation epoch.
      const bool hold = round_policy.phase() == RoundPhase::Connected ||
                        (round_policy.phase() == RoundPhase::Greeting &&
                         narration != Narration::Greeting);
#else
      constexpr bool hold = false;
#endif
      have = !hold && playback.take(chunk, playback.initial_samples(), now(),
                           pikoo::Playback::MaxInitialWaitMs, continuous_audio);
      if (have)
        started = playback.started(chunk);
    }
    if (have) {
      if (current != chunk.epoch || response != chunk.id) {
        converter.reset();
        current = chunk.epoch;
        response = chunk.id;
        last_block = 0;
        logged_gaps = 0;
      }
      const auto errors_before = board::playback_errors();
      const auto generation = board::generation();
      {
        std::lock_guard<std::mutex> lock(play_mutex);
        if (chunk.epoch != playback.epoch())
          continue;
      }
      // Convert only 10 ms at a time. Converting a whole server chunk before
      // feeding I2S creates a silence gap whenever it exceeds the DMA depth.
      bool played = true;
      const size_t block_samples = chunk.sample_rate / 100;
      for (size_t pos = 0; pos < chunk.pcm.size(); pos += block_samples) {
        auto entered = esp_timer_get_time();
        if (last_block && entered - last_block > 45000) {
          auto gap = uint32_t(entered - last_block);
          ++playback_gaps;
          playback_gap_max_us = std::max(playback_gap_max_us.load(), gap);
          if (logged_gaps++ < 5)
            ESP_LOGW("pikoo", "audio supply gap us=%lu", (unsigned long)gap);
        }
        auto conversion_started = esp_timer_get_time();
        const size_t count = std::min(block_samples, chunk.pcm.size() - pos);
        bool written;
        if (chunk.sample_rate == 16000) {
          written = board::play(chunk.pcm.data() + pos, count, generation);
        } else {
          auto output = converter.process(chunk.pcm.data() + pos, count);
          resample_max_us =
              std::max(resample_max_us.load(),
                       uint32_t(esp_timer_get_time() - conversion_started));
          written = board::play(output.data(), output.size(), generation);
        }
        if (!written) {
          played = false;
          break;
        }
        last_block = esp_timer_get_time();
        if (started) {
          ESP_LOGI("pikoo",
                   "audio first block queued samples=%u rate=%u prefill_ms=%u",
                   unsigned(chunk.pcm.size()), chunk.sample_rate,
                   unsigned(prefetched * 1000 / chunk.sample_rate));
          receipt("playback.started", chunk.id);
          started = false;
        }
      }
      if (played) {
        pending.push_back(
            {chunk.id, chunk.pcm.size(), chunk.epoch, now() + 50});
      } else {
        std::lock_guard<std::mutex> lock(play_mutex);
        if (chunk.epoch == playback.epoch()) {
          // The driver may increment its generation before returning an
          // I2S failure. Retire the taken chunk even in that case.
          playback.drained(chunk);
          if (board::playback_errors() != errors_before ||
              generation == board::generation()) {
            playback.reset();
            fail_queue(6);
          }
        }
      }
    } else
      vTaskDelay(pdMS_TO_TICKS(5));
    {
      std::lock_guard<std::mutex> lock(play_mutex);
      while (!pending.empty() && pending.front().due <= now()) {
        auto &p = pending.front();
        playback.drained(p.id, p.samples, p.epoch);
        pending.pop_front();
      }
      for (const auto &id : playback.completed())
        receipt("playback.ended", id);
      if (playback.exhausted())
        fail_queue(7);
    }
  }
}
#if PIKOO_HAS_AUDIO
void capture_task(void *) {
  int count = afe->get_feed_chunksize(afe_data);
  std::vector<int16_t> pcm(count * 2);
  LocalWakeAudio local{};
  uint32_t sequence = 0;
  unsigned failures = 0;
  while (true) {
    health.capture.beat(now());
    const auto epoch = stream_epoch.load();
    const bool wake_only = local_wake_capture();
    if (board::capture(pcm.data(), count)) {
      failures = 0;
      captured_samples += count;
      if (PIKOO_CAMERA_COMPANION && (epoch != stream_epoch ||
          wake_only != local_wake_capture()))
        continue;
      if (!PIKOO_CAMERA_COMPANION || (!wake_only && uploading))
        afe->feed(afe_data, pcm.data());
      if (wake_queue && wake_only) {
        local.epoch = epoch;
        local.sequence = ++sequence;
        local.count = count;
        for (int i = 0; i < count; ++i)
          local.pcm[i] = pcm[2 * i];
        if (xQueueSend(wake_queue, &local, 0) != pdTRUE) {
          ++wake_dropped;
          xQueueReset(wake_queue);
          xQueueSend(wake_queue, &local, 0);
        }
      }
    } else {
      if (!board::microphone_active()) failures = 0;
      else if (++failures == 3 && uploading && epoch == stream_epoch) {
        history.finish(now(), "microphone_read");
        uploading = false;
        net_down = true;
      }
      ++sequence; // I2S gaps break the model's recurrent history.
      vTaskDelay(pdMS_TO_TICKS(10));
    }
  }
}
void processing_task(void *) {
  bool was_awake = true;
  uint32_t wake_sequence = 0, wake_epoch = UINT32_MAX;
  LocalWakeAudio local{};
  std::vector<int16_t> packet(upload_samples);
  size_t used = 0;
  uint32_t packet_epoch = 0;
  const auto process_wake = [&](uint32_t epoch) {
    const bool listening = wake_queue && local_wake_capture();
    if (listening) {
      if (was_awake) {
        wake_reset();
        wake_sequence = 0;
        xQueueReset(wake_queue);
      }
      pikoo::pump_bounded(
          2, [&] { return xQueueReceive(wake_queue, &local, 0) == pdTRUE; },
          [&] {
            if (local.epoch != epoch || !local_wake_capture())
              return;
            if (wake_epoch != local.epoch ||
                (wake_sequence && local.sequence != wake_sequence + 1)) {
              wake_reset();
            }
            wake_epoch = local.epoch;
            wake_sequence = local.sequence;
            const auto at = now();
            const bool testing = local_wake_test();
            if (wake_feed(local.pcm, local.count) && !testing && local_wake_capture()) {
              float energy = 0;
              for (unsigned i = 0; i < local.count; ++i)
                energy += float(local.pcm[i]) * local.pcm[i];
              post_wake({Source::Keyword, epoch, at, wake_trigger_score(),
                         std::sqrt(energy / local.count) / 32768.f});
            }
          });
    } else if (wake_queue) {
      xQueueReset(wake_queue);
      wake_sequence = 0;
    }
    was_awake = !listening;
  };
  while (true) {
    health.processing.beat(now());
#if PIKOO_CAMERA_COMPANION
    const auto fetch_epoch = stream_epoch.load();
    process_wake(fetch_epoch);
    if (!uploading) {
      used = 0;
      // Do not spend a sixth of a 30 ms inference period sleeping on
      // queued microphone data. Still yield to idle and the watchdog.
      vTaskDelay(pdMS_TO_TICKS(local_wake_capture() ? 1 : 5));
      continue;
    }
#endif
    auto r = afe->fetch_with_delay(afe_data, pdMS_TO_TICKS(100));
    if (!r || r->ret_value != ESP_OK)
      continue;
#if PIKOO_CAMERA_COMPANION
    if (fetch_epoch != stream_epoch || !uploading)
      continue;
#endif
    size_t samples = r->data_size / 2;
    processed_samples += samples;
    float power = 0;
    for (size_t j = 0; j < samples; j++)
      power += float(r->data[j]) * r->data[j];
    processed_level = samples ? std::sqrt(power / samples) / 32768.f : 0;
    const auto epoch = stream_epoch.load();
    if (muted) {
      used = 0;
      continue;
    }
    if (!PIKOO_CAMERA_COMPANION)
      process_wake(epoch);
    if (uploading) {
      if (r->vad_state == VAD_SPEECH && board::microphone_level() > .001f)
        speech_at = now();
      if (packet_epoch != epoch) {
        used = 0;
        packet_epoch = epoch;
      }
      size_t pos = 0;
      while (pos < samples) {
        size_t n = std::min<size_t>(upload_samples - used, samples - pos);
        memcpy(packet.data() + used, r->data + pos, n * 2);
        used += n;
        pos += n;
        if (used == upload_samples) {
          Upload u{};
          u.epoch = epoch;
          u.count = upload_samples;
          memcpy(u.pcm, packet.data(), upload_samples * sizeof(int16_t));
          used = 0;
          if (!xQueueSend(upload_queue, &u, 0))
            fail_queue(8);
          upload_peak_frames =
              std::max(upload_peak_frames.load(),
                       size_t(uxQueueMessagesWaiting(upload_queue)));
        }
      }
    } else
      used = 0;
  }
}
#endif
#if PIKOO_HAS_WIFI
std::mutex wifi_policy_mutex;
void on_network_lost() {
#if PIKOO_CAMERA_COMPANION
  if (!round_network)
    return;
#if PIKOO_HAS_CAMERA
  if (vision_token)
    network_lost = true;
#endif
  if (!awake)
    return;
#endif
  history.finish(now(), "wifi_lost");
  gate_off();
  network_lost = true;
  net_down = true;
  board::silence();
}
void apply_wifi() {
  std::lock_guard<std::mutex> lock(wifi_policy_mutex);
  if (!agent_ready || agent_config.ssid.empty())
    return;
  bool enabled = wifi_enabled;
#if PIKOO_CAMERA_COMPANION
  enabled = enabled && round_network;
#endif
  if (!wifi_driver_ready && enabled)
    wifi_driver_ready =
        pikoo::wifi::configure(agent_config.ssid, agent_config.password,
                               on_network_lost) == ESP_OK;
  if (wifi_driver_ready && pikoo::wifi::set_enabled(enabled) != ESP_OK)
    ESP_LOGW("pikoo", "Could not apply the Wi-Fi setting");
}
#endif
#if PIKOO_CAMERA_COMPANION
void set_round_network(bool enabled) {
  enabled = enabled && !local_wake_test();
  round_network = enabled;
#if PIKOO_HAS_WIFI
  apply_wifi();
#endif
}

void round_standby() {
  history.finish(now(), muted ? "muted" : "standby");
  camera_hint_until = 0;
  camera_button_feedback_until = 0;
#if PIKOO_HAS_CAMERA
  ++photo_session;
  reset_photo();
#endif
  request_prompt(RoundPrompt::None);
  end_socket();
  interaction.reset();
  muted ? session.mute() : session.stop();
  next_retry = 0;
  set_round_network(false);
  quiet_until = now() + 500;
  round_policy.standby();
  sync_capture();
}

void round_connect(RoundPrompt prompt, uint64_t at, Wake cause = {}) {
  if (local_wake_test() || muted || stop_request || voice_exit || !audio_ready)
    return;
  if (!cause) cause = {Source::Photo, stream_epoch, at};
  camera_hint_until = 0;
  screen_sleep=false;
  round_policy.connect(at, prompt);
  end_socket();
  history.begin(cause);
  close_code = 0;
  interaction.reset();
  session.stop();
  session.state = State::Connecting;
  request_prompt(audio_ready && audio_enabled ? prompt : RoundPrompt::None);
  set_round_network(!muted && audio_enabled && !agent_config.live.url.empty());
}

void round_offline(uint64_t at) {
#if PIKOO_HAS_CAMERA
  ++photo_session;
  reset_photo();
#endif
  history.finish(at, !audio_ready ? "audio_unavailable" :
                 !agent_ready ? "config_unavailable" :
                 !network_ready() ? "wifi_unavailable" :
                 time(nullptr) < 1700000000 ? "clock_timeout" :
                 !voice_connected ? "connect_timeout" :
                 round_policy.phase() == RoundPhase::Connected ?
                    (prompt_pending() ? "cue_timeout" : "cue_failed") :
                 round_policy.phase() == RoundPhase::Greeting ?
                     (local_audio_at ? "greeting_drain_timeout" : "greeting_timeout")
                 : "offline", close_code);
  journal.fault(boot_id, int(esp_reset_reason()), history.latest());
  round_policy.offline(at);
  request_prompt(RoundPrompt::None);
  end_socket();
  set_round_network(false);
  session.stop();
  session.state = State::Offline;
  if (!muted && audio_enabled && audio_ready && !local_wake_test())
    request_prompt(RoundPrompt::Failure);
  rgb_failure();
}

void start_narration(Narration kind, uint64_t at) {
  session.state = State::Speaking;
  const bool early = kind == Narration::Greeting && local_audio_at;
  local_audio_at = early ? at : 0;
  narration_at = at;
  history.phase(at, kind == Narration::Greeting ? "greeting" :
                kind == Narration::Farewell ? "farewell" : "photo");
  if (early) {
    round_policy.first_speech(at);
    history.greeting(at, true);
    ++live_greetings;
  } else if (kind != Narration::Photo) {
    greeting_control = kind == Narration::Greeting;
    if (!agent.announce(kind == Narration::Farewell)) {
      history.finish(at, greeting_control ? "greeting_enqueue_failed" : "farewell_enqueue_failed");
      net_down = true;
    }
    greeting_control = false;
  }
  narration = kind;
}

bool narration_drained(uint64_t at) {
  if (narration == Narration::None || !local_audio_at ||
      local_audio_at < narration_at || at < local_audio_at + 900)
    return false;
  std::lock_guard<std::mutex> lock(play_mutex);
  return !playback.in_flight() && board::speaker_level() <= .003f;
}

void round_retire(uint64_t at) {
  gate_off();
  // The same Live stream ID carries the goodbye. Drop queued silence
  // without blacklisting the ID as cancellation would.
  {
    std::lock_guard<std::mutex> lock(play_mutex);
    board::silence();
    playback.reset();
  }
  round_policy.retire(at);
  start_narration(Narration::Farewell, at);
}
#endif
#if PIKOO_HAS_CAMERA
void stop_vision() {
  vision_token = 0;
  vision_scope = 0;
  {
    std::lock_guard<std::mutex> lock(backend_mutex);
    if (vision_pending) {
      auto &pending = vision_pending->http;
      mbedtls_platform_zeroize(pending.body.data(), pending.body.size());
      mbedtls_platform_zeroize(pending.authorization.data(),
                               pending.authorization.size());
    }
    vision_pending.reset();
    vision_completed.reset();
  }
}

void reset_photo() {
  if (narration == Narration::Photo)
    narration = Narration::None;
  stop_vision();
  pikoo::camera::cancel();
  photo_flow.clear();
  photo_cold_start = false;
  photo_question.clear();
  photo_speech_at = 0;
  photo_shutter = 0;
  publish_photo();
}

bool photo_screen_ready() {
  return module_seen && board::lcd147::transfer_healthy() && !screen_sleep &&
         camera_enabled && camera_worker && display_ready && display_enabled &&
         board::brightness() > 0;
}

void resume_after_photo(uint64_t at) {
  const bool resume = !photo_cold_start && !muted && audio_enabled &&
                      agent_ready && !agent_config.live.url.empty();
  reset_photo();
  if (!resume)
    round_standby();
  else if (round_policy.phase() == RoundPhase::Chat && voice_connected)
    round_policy.listen(at);
  else
    round_connect(RoundPrompt::None, at);
}

void fail_photo_capture(uint64_t at) {
  resume_after_photo(at);
  camera_button_feedback_until = now() + 2200;
  rgb_failure();
}

void open_viewfinder(uint64_t at) {
  if (local_wake_test()) return;
  screen_sleep=false;
  camera_hint_until = camera_button_feedback_until = 0;
  if (!photo_screen_ready()) {
    camera_button_feedback_until = at + 2200;
    rgb_failure();
    return;
  }
  const auto stage = photo_flow.stage();
  if (stage == PhotoStage::Idle) {
    const auto phase = round_policy.phase();
    if (phase != RoundPhase::Standby && phase != RoundPhase::Chat &&
        phase != RoundPhase::Offline)
      return;
    photo_cold_start = phase != RoundPhase::Chat;
    if (photo_cold_start) {
      round_policy.pause_for_photo();
      gate_off();
      set_round_network(agent_ready && wifi_enabled);
    }
  } else if (stage == PhotoStage::Answer) {
    photo_cold_start = false;
    round_policy.pause_for_photo();
    end_socket();
    session.stop();
    photo_speech_at = 0;
    photo_question.clear();
  }
  pikoo::camera::cancel();
  board::lcd147::show_demo(board::lcd147::Screen::Status);
  photo_flow.preview(at);
  publish_photo();
}

void take_photo(uint64_t at) {
  if (!preview_ready(at) || !board::lcd147::screen_visible() ||
      !photo_flow.capture(0, at))
    return;
  if (round_policy.phase() == RoundPhase::Chat)
    photo_question = agent.recent_visual_question(at);
  round_policy.pause_for_photo();
  request_prompt(RoundPrompt::None);
  gate_off();
  board::silence();
  publish_photo();
  end_socket();
  session.stop();
  set_round_network(agent_ready && wifi_enabled);
  pikoo::camera::snap(photo_flow.photo());
}

void photo_error(uint64_t at, const char *message) {
  const auto request = photo_flow.request();
  if (!photo_flow.complete(request, false, at))
    return;
  stop_vision();
  rgb_failure();
  // Change the overlay without replacing the reviewed JPEG.
  publish_photo(photo_snapshot().image, message);
}

bool confirm_module() {
#if PIKOO_HAS_TOUCH
  if (module_seen && board::module_ack()) return true;
  display_fault();
#endif
  return false;
}
void send_photo(uint32_t revision, uint64_t at) {
  const auto displayed = photo_flow.photo();
  const auto current = photo_snapshot();
  if (current.revision != revision || current.stage != PhotoStage::Review ||
      !current.image || keys_block_send || !photo_screen_ready() ||
      !pikoo::camera_companion::review_evidence(confirm_module(),
          board::lcd147::transfer_healthy(), board::lcd147::screen_visible(),
          current.rendered, displayed) ||
      !photo_flow.send(displayed, current.shown, at))
    return;
  if (!network_ready() || time(nullptr) < 1700000000) {
    photo_error(at, "OFFLINE");
    return;
  }
  if (!backend_handle || agent_config.llm.protocol != "openai_responses" ||
      agent_config.llm.url.empty()) {
    photo_error(at, "VISION UNAVAILABLE");
    return;
  }
  const auto &image = *current.image;
  const auto capacity = 4 * ((image.bytes + 2) / 3) + 1;
  std::string b64(capacity, '\0');
  size_t length = 0;
  if (mbedtls_base64_encode(reinterpret_cast<unsigned char *>(b64.data()),
                            b64.size(), &length, image.jpeg.get(), image.bytes)) {
    photo_error(at, "SEND FAILED");
    return;
  }
  auto request = pikoo::vision_request(agent_config, photo_flow.request(),
      at + 25000, photo_question, std::string_view(b64.data(), length));
  mbedtls_platform_zeroize(b64.data(), b64.size());
  if (!request.token || request.body.empty() || !photo_screen_ready() ||
      stop_request || voice_exit || !board::lcd147::screen_visible() ||
      photo_snapshot().revision != revision || !confirm_module()) {
    mbedtls_platform_zeroize(request.body.data(), request.body.size());
    mbedtls_platform_zeroize(request.authorization.data(), request.authorization.size());
    photo_error(at, "VISION UNAVAILABLE");
    return;
  }
  {
    std::lock_guard<std::mutex> lock(backend_mutex);
    vision_scope = request.scope;
    vision_token = request.token;
    vision_pending = VisionRequest{{photo_session, displayed, photo_flow.request()},
                                   std::move(request)};
  }
  ++photo_sends;
  photo_http_status = 0;
  publish_photo(current.image);
}

void tick_photo(uint64_t at, bool disconnected) {
  if ((!photo_screen_ready() || local_wake_test()) && photo_flow.stage() != PhotoStage::Idle) {
    resume_after_photo(at);
    return;
  }
  std::deque<PhotoEvent> events;
  {
    std::lock_guard<std::mutex> lock(photo_mutex);
    events.swap(photo_events);
  }
  for (const auto &event : events) {
    if (local_wake_test() || event.revision != photo_snapshot().revision || photo_flow.expired(at))
      continue;
    switch (event.action) {
    case PhotoAction::Hint:
      camera_hint_until = at + 1800;
      break;
    case PhotoAction::Open:
    case PhotoAction::Retake:
      open_viewfinder(at);
      break;
    case PhotoAction::Shutter:
      take_photo(at);
      break;
    case PhotoAction::Send:
      send_photo(event.revision, at);
      break;
    case PhotoAction::Cancel:
      if (photo_flow.stage() != PhotoStage::Idle) resume_after_photo(at);
      break;
    default: break;
    }
  }

  switch (photo_flow.stage()) {
  case PhotoStage::Preview:
    if (photo_flow.expired(at))
      resume_after_photo(at);
    else if (!camera_preview && photo_flow.deadline() <= at + 24000)
      fail_photo_capture(at);
    break;
  case PhotoStage::Capture: {
    auto result = pikoo::camera::take();
    if (photo_flow.expired(at) || (result.id && !result.image)) {
      fail_photo_capture(at);
    } else if (result.image && photo_flow.review(result.id, at)) {
      photo_shutter = at;
      if (audio_ready && audio_enabled && !muted)
        request_prompt(RoundPrompt::Shutter);
      ESP_LOGI("camera", "photo_ready id=%lu width=%u height=%u bytes=%u",
               (unsigned long)result.id, result.image->jpeg_width,
               result.image->jpeg_height, unsigned(result.image->bytes));
      publish_photo(std::move(result.image));
    }
    break;
  }
  case PhotoStage::Review:
    if (photo_flow.expired(at))
      resume_after_photo(at);
    break;
  case PhotoStage::Sending: {
    if (disconnected || !network_ready() || photo_flow.expired(at)) {
      photo_error(at, disconnected || !network_ready() ? "OFFLINE" : "SEND TIMEOUT");
      break;
    }
    std::optional<VisionResult> result;
    {
      std::lock_guard<std::mutex> lock(backend_mutex);
      result.swap(vision_completed);
    }
    if (!result || result->ticket.session != photo_session ||
        !photo_flow.matches(result->ticket.photo) ||
        result->ticket.request != photo_flow.request() ||
        result->http.token != result->ticket.request)
      break;
    photo_http_status = result->http.status;
    auto answer = pikoo::vision_answer(result->http);
    if (answer.empty()) {
      const int status = result->http.status;
      photo_error(at, status == 0 ? "VISION NETWORK" :
                      status == 401 || status == 403 ? "CHECK VISION AUTH" :
                      status == 429 ? "VISION BUSY" : "VISION FAILED");
    } else if (photo_flow.complete(result->ticket.request, true, at)) {
      stop_vision();
      photo_cold_start = false;
      publish_photo({}, "", std::move(answer));
      // Keep the answer visible while reconnecting with the capture gate shut.
      if (muted || !audio_enabled || agent_config.live.url.empty())
        photo_speech_at = at;
      else
        round_connect(RoundPrompt::None, at);
    }
    break;
  }
  case PhotoStage::Answer:
    if (photo_speech_at) {
      bool queued;
      {
        std::lock_guard<std::mutex> lock(play_mutex);
        queued = playback.queued() != 0;
      }
      if (narration_drained(at) && voice_connected) {
        reset_photo();
        start_listening();
      } else if (at >= photo_speech_at + 15000 && !queued) {
        // Without a complete playback, do not silently open the microphone.
        reset_photo();
        round_offline(at);
      }
    }
    break;
  case PhotoStage::Idle:
    break;
  }
}

bool speak_photo_on_ready() {
  if (photo_flow.stage() != PhotoStage::Answer)
    return false;
  round_policy.pause_for_photo();
  photo_speech_at = now();
  start_narration(Narration::Photo, photo_speech_at);
  return true;
}
#endif
void publish_state() { visual_state = session.state; }
#if PIKOO_HAS_DISPLAY
void graphics_task(void *) {
  pikoo::eyes::Animator animator;
  while (true) {
    health.display.beat(now());
    auto started = now();
    auto state = visual_state.load();
#if PIKOO_HAS_CAMERA
    pikoo::camera::preview(photo_screen_ready() && board::lcd147::screen_visible() &&
                          photo_snapshot().stage == PhotoStage::Preview &&
                          started >= display_pause_until.load());
#endif
#if PIKOO_CAMERA_COMPANION
    const bool standby = screen_sleep || (round_policy.phase() == RoundPhase::Standby &&
                         started >= camera_button_feedback_until.load() &&
                         started >= camera_hint_until.load());
#if PIKOO_DRIVER_JD9853
    if (display_ready) {
      board::lcd147::suspend(standby);
      if (!board::lcd147::transfer_healthy()) display_fault();
    }
#else
    if (display_ready)
      board::display_enable(!standby && display_enabled);
#endif
    if (standby) {
#if PIKOO_HAS_CAMERA
      camera_preview = false;
#endif
      vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }
#endif
    // USB-only A/B diagnosis; automatically recover animation after two
    // minutes. Does not change audio, model, volume or persistent
    // configuration.
    if (started < display_pause_until.load()) {
#if PIKOO_HAS_CAMERA
      camera_preview = false;
#endif
      vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }
    pikoo::eyes::Input input{};
    input.state = pikoo::eye_state(state);
    if (!voice_connected &&
        (state == State::Listening || state == State::Thinking ||
         state == State::Speaking))
      input.state = pikoo::eyes::State::Offline;
    input.time_ms = started;
    input.level =
        std::min(1.f, (state == State::Speaking ? board::output_level()
                                                : board::microphone_level()) *
                          8);
    const char *label = "";
    if (!config_ready) {
      input.state = pikoo::eyes::State::Boot;
      label = "USB SETUP";
    } else if (local_wake_test())
      label = state == State::Muted ? "TEST MIC OFF" : "WAKE TEST";
    else if (state == State::Muted)
      label = "MIC OFF";
    else if (state == State::Offline)
      label = "OFFLINE";
    else if (state == State::Connecting)
      label = "CONNECTING";
    else if (state == State::AuthError)
      label = "CHECK CONFIG";
    pikoo::eyes::Pose pose;
    {
      std::lock_guard<std::mutex> lock(body_mutex);
      body.input(input, started);
      pose = animator.update(input);
      body.pose(pose, started);
    }
    if (PIKOO_VIEW_STATUS && !*label) {
      if (!network_ready())
        label = "OFFLINE";
      else if (state == State::Speaking)
        label = "SPEAKING";
      else if (state == State::Thinking || (voice_connected && backend_scope.load() != 0))
        label = "THINKING";
      else if (state == State::Listening)
        label = "LISTENING";
      else
        label = "READY";
    }
    if (display_ready && display_enabled) {
#if PIKOO_VIEW_STATUS
#if PIKOO_CAMERA_COMPANION
      if (started < camera_hint_until.load())
        label = "HOLD CAMERA KEY";
      else if (started < camera_button_feedback_until.load())
        label = "CAMERA NOT READY";
      else if (round_policy.phase() == RoundPhase::Farewell)
        label = "SEE YOU SOON";
      else if (!strcmp(label, "READY") && !PIKOO_HAS_CAMERA)
        label = "NO CAMERA";
#endif
      board::lcd147::Scene scene{agent_config.name, label, network_ready(),
                                usb_serial_jtag_is_connected()};
      scene.level = input.level;
#if PIKOO_HAS_CAMERA
      const auto photo = photo_snapshot();
      auto image = photo.image;
      if (photo.stage == PhotoStage::Review || photo.stage == PhotoStage::Sending) {
        scene.screen = photo.stage == PhotoStage::Sending
                           ? board::lcd147::Screen::Sending : board::lcd147::Screen::Review;
        scene.status = photo.message;
        if (photo.stage == PhotoStage::Review) {
          scene.remaining = photo.deadline > started ? (photo.deadline - started + 999) / 1000 : 0;
          scene.fade = photo.shown && started > photo.shown
                         ? std::min<uint64_t>(6, (started - photo.shown) / 100) : 0;
        }
      } else if (photo.stage == PhotoStage::Answer) {
        scene.screen = board::lcd147::Screen::Answer;
        scene.answer = photo.answer;
        scene.frame_id = photo.photo;
      } else if (photo.stage == PhotoStage::Capture) {
        scene.status = "CAPTURING";
      } else if (photo.stage == PhotoStage::Preview) {
        image = pikoo::camera::latest(started);
        if (image)
          scene.screen = board::lcd147::Screen::Preview;
        else
          scene.status = "CAMERA STARTING";
      }
      if (image) {
        scene.frame = {image->pixels.get(), image->width, image->height, image->width};
        scene.frame_id = image->at;
      }
      const bool displayed = board::lcd147::draw(scene);
      static unsigned failed_frames = 0;
      if (displayed) failed_frames = 0;
      else if (!board::lcd147::transfer_healthy() || ++failed_frames >= 3) display_fault();
      const bool visible = displayed && module_seen && board::lcd147::screen_visible();
      std::lock_guard<std::mutex> lock(photo_mutex);
      if (photo_display.revision == photo.revision) {
        if (!visible || !image || !scene.frame || photo.stage != PhotoStage::Review) {
          photo_display.shown = 0;
          photo_display.rendered = 0;
        } else if (!photo_display.shown) {
          photo_display.rendered = photo.photo;
          photo_display.shown = now();
        }
        camera_preview = visible && scene.screen == board::lcd147::Screen::Preview;
        preview_frame_at = camera_preview ? scene.frame_id : 0;
      }
#else
      static unsigned failed_frames = 0;
      if (board::lcd147::draw(scene)) failed_frames = 0;
      else if (!board::lcd147::transfer_healthy() || ++failed_frames >= 3) display_fault();
#endif
#else
      board::display_frame(pose, label);
#endif
    }
#if PIKOO_HAS_CAMERA
    if (!display_ready || !display_enabled)
      camera_preview = false;
#endif
    auto elapsed = now() - started;
    vTaskDelay(pdMS_TO_TICKS(elapsed < 50 ? 50 - elapsed : 1));
  }
}
#endif
#if PIKOO_HAS_RGB
void rgb_task(void *) {
  TickType_t next = xTaskGetTickCount();
  while (true) {
    board::rgb::Snapshot state;
    state.idle_percent=idle_percent;
    state.enabled = rgb_enabled;
    state.ready = rgb_ready;
#if PIKOO_DRIVER_JD9853
    state.screen_visible = display_ready && display_enabled &&
                           board::lcd147::screen_visible();
#elif PIKOO_HAS_DISPLAY
    state.screen_visible = display_ready && display_enabled && board::brightness() > 0;
#endif
    state.connecting = !muted && visual_state == State::Connecting;
    state.microphone = uploading && board::microphone_active();
    state.speaker = board::speaker_level();
    state.thinking = voice_connected && backend_scope.load() != 0;
#if PIKOO_HAS_CAMERA
    PhotoStage photo;
    {
      std::lock_guard<std::mutex> lock(photo_mutex);
      photo = photo_display.stage;
    }
    state.preview = preview_ready(now()) && state.screen_visible && camera_enabled;
    state.shutter_at = photo_shutter;
    if (photo == PhotoStage::Review)
      state.photo = board::rgb::PhotoStage::Review;
    else if (photo == PhotoStage::Sending && vision_token)
      state.photo = board::rgb::PhotoStage::Sending;
#endif
#if PIKOO_CAMERA_COMPANION
    if (round_policy.phase() == RoundPhase::Standby)
      state.enabled = false;
#endif
    board::rgb::tick(state, now());
    vTaskDelayUntil(&next, pdMS_TO_TICKS(board::rgb::RefreshMs));
  }
}
void report_rgb() {
  const auto status = board::rgb::status();
  auto payload = pikoo::object();
  cJSON_AddStringToObject(payload.get(), "effect",
                          board::rgb::name(status.effect).data());
  cJSON_AddBoolToObject(payload.get(), "ready", rgb_ready);
  cJSON_AddBoolToObject(payload.get(), "enabled", rgb_enabled);
  cJSON_AddBoolToObject(payload.get(), "microphone", status.microphone);
  cJSON_AddBoolToObject(payload.get(), "preview", status.preview);
  cJSON_AddBoolToObject(payload.get(), "test", status.test);
  cJSON_AddNumberToObject(payload.get(), "writes", status.writes);
  cJSON_AddNumberToObject(payload.get(), "errors", status.errors);
  char pixels[6 * board::rgb::Pixels + 1]{};
  for (unsigned i = 0; i < status.frame.size(); ++i) {
    const auto &pixel = status.frame[i];
    std::snprintf(pixels + i * 6, 7, "%02x%02x%02x", unsigned(pixel.r),
                  unsigned(pixel.g), unsigned(pixel.b));
  }
  cJSON_AddStringToObject(payload.get(), "pixels", pixels);
  const auto wire = "PIKOO_RGB " + pikoo::json(payload.get()) + "\n";
  std::lock_guard<std::mutex> lock(usb_output_mutex);
  usb_serial_jtag_write_bytes(wire.data(), wire.size(), pdMS_TO_TICKS(100));
}
#endif
[[maybe_unused]] void control_action(pikoo::Button::Action action) {
#if PIKOO_CAMERA_COMPANION
#endif
  if (!config_ready)
    return;
  if (action == pikoo::Button::Double) {
    board::silence();
    gate_off();
    queue_body("body_perform", R"({"action":"sleep"})");
  } else if (action == pikoo::Button::Press) {
    auto state = visual_state.load();
    if (state == State::Speaking || state == State::Thinking) {
      board::silence();
      queue_body("body_perform", R"({"action":"stop_speaking"})");
    } else if (state == State::Idle || state == State::Offline)
      post_wake({Source::Button, stream_epoch, now()});
  } else if (action == pikoo::Button::Hold) {
    muted = !muted;
    gate_off();
    board::silence();
    if (config_ready)
      sync_capture();
    stop_request = true;
  }
}
void diagnostics() {
#if PIKOO_HAS_WIFI
  const int rssi = pikoo::wifi::rssi();
#else
  const int rssi = 0;
#endif
  ESP_LOGI(
      "diag",
      "board=%s version=%s state=%d wifi=%d muted=%d upload=%d frames=%lu "
      "reconnects=%lu heap=%u min_heap=%u internal=%u internal_min=%u "
      "largest=%u playback_peak_samples=%u upload_peak_frames=%u "
      "backend_stack_free=%u psram=%u fps=%.1f "
      "mic=%.5f ref=%.5f output=%.5f rx_errors=%lu tx_errors=%lu reset=%d "
      "uptime_ms=%llu wake_max_us=%lu wake_calls=%lu capture_stack_free=%u "
      "process_stack_free=%u mic_peak=%.5f ref_peak=%.5f received_audio=%lu "
      "captured_samples=%lu processed_samples=%lu uploaded_samples=%lu "
      "processed_level=%.5f render_us=%lu transfer_us=%lu send_us=%lu "
      "send_max_us=%lu resample_max_us=%lu receive_max_us=%lu volume_db=%d "
      "dac_reg=%d rssi=%d playback_gaps=%lu playback_gap_max_us=%lu "
      "wake_score=%.3f wake_peak=%.3f wake_raw_peak=%.3f wake_hits=%lu "
      "wake_errors=%lu wake_dropped=%lu wake_test=%d "
      "frame_tx=%lu frame_tx_errors=%lu stop_max_us=%lu upload_pending=%u "
      "session_steps=%lu tx_holds=%lu sender_stack_free=%u "
      "wake_model_sha=%s wake_policy_sha=%s",
      pikoo::hardware::Name, esp_app_get_description()->version, int(visual_state.load()),
      int(network_ready()), int(muted.load()), int(uploading.load()),
      (unsigned long)upload_count.load(), (unsigned long)reconnect_count.load(),
      unsigned(esp_get_free_heap_size()),
      unsigned(esp_get_minimum_free_heap_size()),
      unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
      unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)),
      unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)),
      unsigned(playback_peak_samples.load()),
      unsigned(upload_peak_frames.load()),
      unsigned(backend_handle ? uxTaskGetStackHighWaterMark(backend_handle)
                              : 0),
      unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
      board::display_fps(), board::microphone_level(), board::reference_level(),
      board::output_level(), (unsigned long)board::capture_errors(),
      (unsigned long)board::playback_errors(), int(esp_reset_reason()),
      (unsigned long long)now(), (unsigned long)wake_max_inference_us(),
      (unsigned long)wake_inference_count(),
      unsigned(capture_handle ? uxTaskGetStackHighWaterMark(capture_handle)
                              : 0),
      unsigned(process_handle ? uxTaskGetStackHighWaterMark(process_handle)
                              : 0),
      board::microphone_peak(), board::reference_peak(),
      (unsigned long)received_audio_count.load(),
      (unsigned long)captured_samples.load(),
      (unsigned long)processed_samples.load(),
      (unsigned long)uploaded_samples.load(), processed_level.load(),
      (unsigned long)board::display_render_us(),
      (unsigned long)board::display_transfer_us(),
      (unsigned long)send_last_us.load(), (unsigned long)send_max_us.load(),
      (unsigned long)resample_max_us.load(),
      (unsigned long)receive_max_us.load(), board::volume_db(),
      board::volume_register(), rssi, (unsigned long)playback_gaps.load(),
      (unsigned long)playback_gap_max_us.load(), wake_score(),
      wake_peak_score(), wake_raw_peak_score(),
      (unsigned long)wake_detection_count(), (unsigned long)wake_error_count(),
      (unsigned long)wake_dropped.load(), int(local_wake_test()),
      (unsigned long)pikoo::coalesced_frames(),
      (unsigned long)pikoo::frame_write_errors(),
      (unsigned long)transport_stop_max_us.load(),
      unsigned(upload_queue ? uxQueueMessagesWaiting(upload_queue) : 0),
      (unsigned long)session_steps.load(), (unsigned long)tx_holds.load(),
      unsigned(sender_handle ? uxTaskGetStackHighWaterMark(sender_handle) : 0),
      wake_model_identity(), wake_policy_identity());
}
std::atomic<bool> sd_enabled{false}, sd_ready{false};
#if PIKOO_HAS_SD
TaskHandle_t sd_worker = nullptr;
std::atomic<uint64_t> sd_bytes{0};
std::atomic<esp_err_t> sd_error{ESP_OK};
std::atomic<uint32_t> sd_request{0}, sd_completed{0};

void update_sd(void *) {
  while (true) {
    const auto request = sd_request.load();
    uint64_t capacity = 0;
    const bool enabled = sd_enabled;
    auto result = enabled ? board::sd_mount(capacity) : board::sd_unmount();
    sd_bytes = capacity;
    sd_error = result;
    sd_ready = enabled && result == ESP_OK;
    sd_completed = request;
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
  }
}
#endif
const pikoo::Plugin extensions[] = {
    {"wifi", bool(PIKOO_HAS_WIFI), wifi_enabled,
     [] {
       if (agent_config.ssid.empty())
         return PluginState::NeedsConfig;
       if (network_ready())
         return PluginState::Ready;
       return wifi_driver_ready ? PluginState::Connecting
                                : PluginState::Unavailable;
     },
     nullptr,
#if PIKOO_HAS_WIFI
     [](bool) { apply_wifi(); }
#else
     nullptr
#endif
    },
    {"audio", bool(PIKOO_HAS_AUDIO), audio_enabled,
     [] { return readiness(audio_ready); }, nullptr,
     [](bool on) {
       if (!on) {
         gate_off();
         board::silence();
         stop_request = true;
       }
     }},
    volume_plugin,
    {"camera", bool(PIKOO_HAS_CAMERA), camera_enabled,
#if PIKOO_HAS_CAMERA
     [] { return readiness(module_seen && camera_worker && pikoo::camera::detected()); }
#else
     [] { return PluginState::Unavailable; }
#endif
    },
    {"wake", bool(PIKOO_HAS_WAKE), wake_enabled,
     [] { return readiness(wake_ready); }, [] { return audio_enabled.load(); },
     [](bool on) {
       if (!on) {
         ++stream_epoch;
         wakes.reset();
         wake_cancel_diagnostics();
         wake_test_until_ms = 0;
       }
     }},
    {"display", bool(PIKOO_HAS_DISPLAY), display_enabled,
     [] { return readiness(display_ready); }, nullptr,
     [](bool on) {
       if (display_ready)
         board::display_enable(on);
     }},
    {"button", bool(PIKOO_HAS_BUTTON), button_enabled,
     [] { return readiness(button_ready); }},
    {"touch", bool(PIKOO_HAS_TOUCH), touch_enabled,
     [] { return readiness(touch_ready); },
     [] { return display_enabled.load(); }},
    {"rgb", bool(PIKOO_HAS_RGB), rgb_enabled,
     [] { return readiness(rgb_ready); }},
    {"sd", bool(PIKOO_HAS_SD), sd_enabled, [] { return readiness(sd_ready); },
     nullptr,
#if PIKOO_HAS_SD
     [](bool) {
       if (sd_worker) {
         ++sd_request;
         xTaskNotifyGive(sd_worker);
         ESP_LOGI(
             "pikoo",
             "SD setting saved; query status after the mount task completes");
       }
     },
#else
     nullptr,
#endif
     true},
};
#include "agent_tools.inc"

bool plugin_startup_enabled(const pikoo::Plugin &plugin) {
  for (const auto &config : agent_config.plugins)
    if (config.id == plugin.id)
      return config.enabled;
  for (const auto &entry : pikoo::hardware::Defaults)
    if (entry.extension && std::strcmp(entry.extension, plugin.id) == 0)
      return entry.enabled;
  return plugin.default_enabled;
}
void load_extensions() {
  for (const auto &e : extensions)
    e.enabled = e.compiled && plugin_startup_enabled(e);
  nvs_handle_t nvs;
  if (nvs_open("extensions", NVS_READONLY, &nvs) != ESP_OK)
    return;
  for (const auto &e : extensions) {
    uint8_t enabled;
    if (e.compiled && nvs_get_u8(nvs, e.id, &enabled) == ESP_OK)
      e.enabled = enabled != 0;
  }
  nvs_close(nvs);
}
void report_extensions() {
  auto status = pikoo::object();
  cJSON_AddNumberToObject(status.get(),"agent_version",3);
  cJSON_AddNumberToObject(status.get(), "task_failures", health.failures.load());
  cJSON_AddBoolToObject(status.get(), "session_progress",
                        session_started && !health.session.late(now(), 5000));
  const auto last = history.latest();
  cJSON_AddNumberToObject(status.get(), "boot_id", boot_id);
  cJSON_AddNumberToObject(status.get(), "uptime_ms", now());
  cJSON_AddNumberToObject(status.get(), "uploaded_samples", uploaded_samples);
  cJSON_AddNumberToObject(status.get(), "live_attempts", reconnect_count);
  cJSON_AddBoolToObject(status.get(), "wake_test", local_wake_test());
  cJSON_AddBoolToObject(status.get(), "uploading", uploading);
  cJSON_AddBoolToObject(status.get(), "muted", muted);
  cJSON_AddNumberToObject(status.get(), "reset_reason", int(esp_reset_reason()));
  cJSON_AddNumberToObject(status.get(), "session_id", last.session);
  cJSON_AddStringToObject(status.get(), "wake_source", name(last.wake.source));
  cJSON_AddNumberToObject(status.get(), "wake_score_at_trigger", last.wake.score);
  cJSON_AddNumberToObject(status.get(), "wake_audio_rms", last.wake.rms);
  cJSON_AddNumberToObject(status.get(), "button_duration_ms", last.wake.duration);
  cJSON_AddStringToObject(status.get(), "last_session_phase", last.phase);
  cJSON_AddStringToObject(status.get(), "last_disconnect_reason", last.reason);
  cJSON_AddNumberToObject(status.get(), "ws_close_code", last.close);
  cJSON_AddBoolToObject(status.get(), "greeting_requested", last.requested);
  cJSON_AddBoolToObject(status.get(), "greeting_audio_received", last.received);
  cJSON_AddNumberToObject(status.get(), "audio_rx_errors", board::capture_errors());
  cJSON_AddNumberToObject(status.get(), "audio_tx_errors", board::playback_errors());
  cJSON_AddBoolToObject(status.get(),"screen_sleep",screen_sleep);
  for (const auto &e : extensions)
    cJSON_AddStringToObject(status.get(), e.id,
                            pikoo::plugin_state_name(e.state()));
  cJSON_AddStringToObject(status.get(), "eyes",
                          !PIKOO_VIEW_EYES ? "absent"
                          : !display_enabled                    ? "disabled"
                          : display_ready                       ? "ready"
                                          : "unavailable");
#if PIKOO_HAS_SD
  cJSON_AddBoolToObject(status.get(), "sd_busy", sd_request.load() != sd_completed.load());
  cJSON_AddBoolToObject(status.get(), "sd_mounted", sd_ready);
  cJSON_AddNumberToObject(status.get(), "sd_capacity_bytes", sd_ready ? sd_bytes.load() : 0);
  cJSON_AddStringToObject(status.get(), "sd_error", esp_err_to_name(sd_error));
#endif
#if PIKOO_DRIVER_JD9853
  const auto rotation = board::lcd147::rotation();
  const auto panel = board::lcd147::panel(rotation);
  cJSON_AddStringToObject(status.get(), "display_panel", "jd9853-1.47");
  cJSON_AddNumberToObject(status.get(), "display_width", panel.width);
  cJSON_AddNumberToObject(status.get(), "display_height", panel.height);
  cJSON_AddNumberToObject(status.get(), "display_rotation", rotation);
  cJSON_AddBoolToObject(status.get(), "display_usb_host",
                        usb_serial_jtag_is_connected());
  cJSON_AddBoolToObject(status.get(), "display_visible", board::lcd147::screen_visible());
#endif
#if PIKOO_HAS_CAMERA
  const auto photo = photo_snapshot();
  constexpr const char *stages[] = {"idle", "preview", "capturing", "review", "sending", "answer"};
  cJSON_AddBoolToObject(status.get(), "camera_preview", preview_ready(now()));
  cJSON_AddBoolToObject(status.get(), "confirmation_ready",
                        pikoo::camera_companion::confirmation_ready(photo.shown, now()));
  cJSON_AddStringToObject(status.get(), "photo_stage", stages[unsigned(photo.stage)]);
  cJSON_AddNumberToObject(status.get(), "camera_preview_frames", pikoo::camera::preview_frames());
  cJSON_AddNumberToObject(status.get(), "camera_photos", pikoo::camera::captured_frames());
  cJSON_AddNumberToObject(status.get(), "camera_confirmed_requests", photo_sends);
  cJSON_AddNumberToObject(status.get(), "camera_http_status", photo_http_status);
  cJSON_AddNumberToObject(status.get(), "photo_silence_frames", photo_silence_frames);
  cJSON_AddStringToObject(status.get(), "camera_error", pikoo::camera::error());
#endif
  cJSON_AddStringToObject(status.get(), "interaction_preset", pikoo::hardware::Interaction);
  cJSON_AddStringToObject(status.get(), "display_view", pikoo::hardware::DisplayView);
  auto *drivers = cJSON_AddObjectToObject(status.get(), "drivers");
  if (drivers) {
    for (const auto &entry : pikoo::hardware::Drivers) {
      if (!entry.instance)
        break;
      auto *details = cJSON_AddObjectToObject(drivers, entry.instance);
      if (details) {
        cJSON_AddStringToObject(details, "driver", entry.driver);
        cJSON_AddStringToObject(details, "model", entry.model);
      }
    }
  }
#if PIKOO_CAMERA_COMPANION
  cJSON_AddBoolToObject(status.get(), "boot_auto_allowed", journal.automatic);
  cJSON_AddStringToObject(status.get(), "previous_boot_fault", journal.previous);
  cJSON_AddBoolToObject(status.get(), "camera_button_feedback",
                        now() < camera_button_feedback_until.load());
  cJSON_AddBoolToObject(status.get(), "camera_key_ready", camera_key_ready);
  cJSON_AddBoolToObject(status.get(), "conversation_key_ready", conversation_key_ready);
  cJSON_AddStringToObject(status.get(), "last_key_action", last_key_action.load());
  cJSON_AddStringToObject(status.get(), "interaction", pikoo::camera_companion::name(round_policy.phase()));
  cJSON_AddStringToObject(status.get(), "microphone_mode",
                          !board::microphone_active() ? "off"
                          : uploading ? "live" : "local_wake");
  cJSON_AddBoolToObject(status.get(), "live_open", voice_connected);
#if PIKOO_HAS_WIFI
  cJSON_AddBoolToObject(status.get(), "wifi_radio", pikoo::wifi::radio_running());
#endif
  cJSON_AddNumberToObject(status.get(), "live_greetings", live_greetings);
  cJSON_AddNumberToObject(status.get(), "live_farewells", live_farewells);
  cJSON_AddNumberToObject(status.get(), "ringback_bursts",
                         prompts_played[unsigned(RoundPrompt::Ringback)].load());
  cJSON_AddNumberToObject(status.get(), "connected_cues",
                         prompts_played[unsigned(RoundPrompt::Connected)].load());
#endif
  const auto panel_state = display_enabled ? panel_health.load() : Health::Disabled;
  auto camera_state = camera_enabled ? Health::Unprobed : Health::Disabled;
#if PIKOO_HAS_CAMERA
  if (camera_enabled) {
    const auto error = pikoo::camera::error();
    camera_state = !module_seen ? Health::Unprobed : !camera_worker ? Health::Fault :
        pikoo::camera::detected() ? Health::Ready :
        !strcmp(error, "not_probed") ? Health::Unprobed :
        !strcmp(error, "ESP_ERR_NOT_FOUND") ? Health::Missing : Health::Fault;
  }
#endif
  cJSON_AddStringToObject(status.get(), "display_health", health_name(panel_state));
  cJSON_AddStringToObject(status.get(), "camera_health", health_name(camera_state));
  auto presence = [&](const char *key, Health h) {
    if (h == Health::Ready || h == Health::Missing)
      cJSON_AddBoolToObject(status.get(), key, h == Health::Ready);
    else cJSON_AddNullToObject(status.get(), key);
  };
  presence("display_present", panel_state);
  presence("camera_present", camera_state);
  cJSON_AddBoolToObject(status.get(), "memory", family_ready);
  cJSON_AddStringToObject(status.get(), "memory_mode", family_ready ? "persistent" : "session_only");
  cJSON_AddBoolToObject(status.get(), "live_configured",
                        agent_ready && !agent_config.live.url.empty());
  cJSON_AddBoolToObject(status.get(), "llm_configured",
                        agent_ready && !agent_config.llm.url.empty());
  cJSON_AddBoolToObject(status.get(), "search_configured",
                        agent_ready && agent_config.search_enabled);
  printf("PIKOO_EXTENSIONS %s\n", pikoo::json(status.get()).c_str());
}
void setting_extension(const char *command) {
  for (const auto &e : extensions) {
    const size_t length = strlen(e.id);
    if (strncmp(command, e.id, length) || command[length] != ' ')
      continue;
    const auto value = command + length + 1;
    const bool restore_default = !strcmp(value, "default");
    const bool on =
        restore_default ? plugin_startup_enabled(e) : !strcmp(value, "on");
    if ((!restore_default && !on && strcmp(value, "off")) || !e.compiled) {
      ESP_LOGW("pikoo", "extension change rejected");
      return;
    }
    nvs_handle_t nvs;
    if (nvs_open("extensions", NVS_READWRITE, &nvs) != ESP_OK) {
      ESP_LOGW("pikoo", "extension setting could not be saved");
      return;
    }
    const auto updated =
        restore_default ? nvs_erase_key(nvs, e.id) : nvs_set_u8(nvs, e.id, on);
    const bool saved =
        (updated == ESP_OK ||
         (restore_default && updated == ESP_ERR_NVS_NOT_FOUND)) &&
        nvs_commit(nvs) == ESP_OK;
    nvs_close(nvs);
    if (!saved) {
      ESP_LOGW("pikoo", "extension setting could not be saved");
      return;
    }
    e.enabled = on;
    if (e.on_change)
      e.on_change(on);
    sync_capture();
    report_extensions();
    return;
  }
  ESP_LOGW("pikoo", "unknown extension");
}
void controls_task(void *) {
#if PIKOO_HAS_BUTTON
  pikoo::Button button(pikoo::hardware::ShutterButton);
#if PIKOO_CAMERA_COMPANION
  pikoo::KeyPair keys;
  bool watching_keys = false;
  uint64_t key_sample = 0, retry_keys = 0;
  unsigned key_failures = 0;
#endif
#endif
#if PIKOO_HAS_BUTTON
  uint64_t watch_button_until = 0;
  bool suppress_button = false, have_button_level = false, watched_down = false;
  esp_err_t watched_error = ESP_OK;
#endif
  [[maybe_unused]] bool watch_touch = false;
  char command[512]{};
  size_t used = 0;
  // ESP32-S3 can boot normally after a USJ control-line reset while its USB
  // peripheral stops responding (esp-idf#18996). Reattach once on startup,
  // before installing its driver, so recovery does not require a power cycle.
  // The host sees a brief disconnect; flash, NVS and the CPU are unchanged.
  const usb_serial_jtag_pull_override_vals_t detached{};
  usb_serial_jtag_ll_phy_enable_pull_override(&detached);
  vTaskDelay(pdMS_TO_TICKS(500));
  PERIPH_RCC_ATOMIC() { usb_serial_jtag_ll_reset_register(); }
  usb_serial_jtag_driver_config_t usb{};
  usb.tx_buffer_size = 2048;
  usb.rx_buffer_size = 256;
  const bool usb_ok = usb_serial_jtag_driver_install(&usb) == ESP_OK;
  if (!usb_ok) health.fail(TaskHealth::Usb);
  // Share the installed driver's FIFO ownership with stdout. The default
  // console writes directly to the hardware and busy-waits for large exports.
  if (usb_ok) usb_serial_jtag_vfs_use_driver();
  usb_log_buffer = static_cast<char *>(
      heap_caps_malloc(4096, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (usb_ok && usb_log_buffer) esp_log_set_vprintf(usb_log_write);
  else health.fail(TaskHealth::Usb);
  uint64_t report = 0, last_tone = 0;
  enum class Transfer { None, Credentials, Import, Recover };
  Transfer transfer = Transfer::None;
  std::string payload;
  uint64_t transfer_deadline = 0;
  bool too_long = false, command_overflow = false;
#if PIKOO_HAS_CAMERA
  [[maybe_unused]] bool camera_touch_down = true;
  [[maybe_unused]] uint64_t touch_retry = 0;
  [[maybe_unused]] unsigned touch_errors = 0;
#if PIKOO_HAS_BUTTON
  uint32_t held_revision = 0;
  PhotoStage held_stage = PhotoStage::Idle;
  bool held_ready = false;
#endif
#endif
  while (true) {
#if PIKOO_HAS_BUTTON
#if PIKOO_CAMERA_COMPANION
    if (pikoo::hardware::ShutterButton || conversation_key_ready) {
      const auto at = now();
      const bool watching = at < watch_button_until;
      bool camera_down = false, voice_down = false;
      const bool enabled = button_ready && button_enabled;
      const bool gap = key_sample && at - key_sample > 100;
      key_sample = at;
      const bool sample = enabled && at >= retry_keys;
      const bool ok = sample && board::user_buttons_read(
          camera_key_ready, conversation_key_ready, camera_down, voice_down) == ESP_OK;
      if (sample && !ok) {
        if (!key_failures) history.note(at, "key_bus_error");
        key_failures = std::min(6u, key_failures + 1);
        retry_keys = at + (25u << key_failures);
      } else if (ok)
        key_failures = 0;
      if (gap || watching != watching_keys || !ok) {
        keys.reset(at);
        keys_block_send = enabled;
        watching_keys = watching;
      } else {
        const auto ev = keys.update(camera_down, voice_down, at);
        keys_block_send = voice_down || camera_down || ev.chord || watching;
        if (watching) {
          if (!have_button_level || ev.camera_down || ev.camera_up || ev.voice_down ||
              ev.voice_up || ev.camera || ev.voice) {
            printf("PIKOO_BUTTON camera=%d conversation=%d camera_action=%d conversation_action=%d chord=%d\n",
                   camera_down, voice_down, int(ev.camera), int(ev.voice), ev.chord);
            have_button_level = true;
          }
        } else if (ev.voice == pikoo::Button::Hold) {
          last_key_action = "conversation.hold";
          board::silence();
          gate_off();
          voice_exit = true;
        } else if (ev.voice == pikoo::Button::Press) {
          last_key_action = "conversation.press";
          post_wake({Source::K2, stream_epoch, at, 0, 0, ev.duration});
        } else {
#if PIKOO_HAS_CAMERA
          if (ev.camera_down) {
            const auto shown = photo_snapshot();
            held_revision = shown.revision;
            held_stage = shown.stage;
            held_ready = shown.stage == PhotoStage::Preview ? preview_ready(at) :
                pikoo::camera_companion::confirmation_ready(shown.shown, at);
          }
#endif
          if (ev.camera != pikoo::Button::None) {
            const bool hold = ev.camera == pikoo::Button::Hold;
            last_key_action = hold ? "camera.hold" : "camera.press";
#if PIKOO_HAS_CAMERA
            const auto action = pikoo::camera_companion::camera_action(held_stage, hold, held_ready);
            if (action != PhotoAction::Send || !keys_block_send)
              local_photo_action(action, held_revision);
#else
            photo_press = true;
#endif
          }
        }
      }
    } else
#endif
    if (button_ready && button_enabled) {
      bool down = false;
      const auto at = now();
      const auto result = board::user_button_read(down);
      if (at < watch_button_until) {
        if (result != watched_error) {
          printf("PIKOO_BUTTON read=%s\n", esp_err_to_name(result));
          watched_error = result;
        }
        if (result == ESP_OK) {
          const auto action = button.update(down, at);
          if (!have_button_level || down != watched_down ||
              action != pikoo::Button::None) {
            printf("PIKOO_BUTTON down=%d action=%s\n", int(down),
                   action == pikoo::Button::Press ? "short" :
                   action == pikoo::Button::Hold ? "long" : "none");
            watched_down = down;
            have_button_level = true;
          }
        }
      } else if (result == ESP_OK) {
        if (!suppress_button) {
          const auto action = button.update(down, at);
          control_action(action);
        } else if (!down) {
          button = pikoo::Button(pikoo::hardware::ShutterButton);
          suppress_button = false;
        }
      }
    } else
      button = pikoo::Button(pikoo::hardware::ShutterButton);
#endif
#if PIKOO_HAS_TOUCH
#if PIKOO_HAS_CAMERA
    const auto displayed = photo_snapshot();
    const bool preview = displayed.stage == PhotoStage::Preview && preview_ready(now());
    if (display_enabled && touch_enabled && touch_ready && now() >= touch_retry &&
        board::lcd147::screen_visible() &&
        (preview || displayed.stage == PhotoStage::Review || displayed.stage == PhotoStage::Sending)) {
      uint16_t x, y;
      const auto sample = board::touch_read(x, y);
      const bool down = sample == board::TouchSample::Down;
      if (sample == board::TouchSample::Error) {
        camera_touch_down = true; // require a real release after an error
        touch_retry = now() + (100u << std::min(4u, touch_errors++));
        if (touch_errors >= 3) {
          touch_ready = false;
          if (!board::module_ack()) display_fault();
        }
      } else touch_errors = 0;
      if (down && !camera_touch_down && !keys_block_send) {
        const auto angle = board::lcd147::rotation();
        const auto point = board::lcd147::map_touch(angle, x, y);
        if (point) {
          using board::lcd147::Screen;
          const auto screen = preview ? Screen::Preview :
              displayed.stage == PhotoStage::Review ? Screen::Review : Screen::Sending;
          const auto action = board::lcd147::touch_action(board::lcd147::panel(angle), screen, *point);
          if (action == board::lcd147::Action::Shutter)
            local_photo_action(PhotoAction::Shutter, displayed.revision);
          else if (action == board::lcd147::Action::Cancel)
            local_photo_action(PhotoAction::Cancel, displayed.revision);
          else if (displayed.stage == PhotoStage::Review &&
                   pikoo::camera_companion::confirmation_ready(displayed.shown, now())) {
            if (action == board::lcd147::Action::Retake)
              local_photo_action(PhotoAction::Retake, displayed.revision);
            else if (action == board::lcd147::Action::Send)
              local_photo_action(PhotoAction::Send, displayed.revision);
          }
        }
      }
      camera_touch_down = sample != board::TouchSample::Released;
    } else
      camera_touch_down = true;
#endif
    if (watch_touch && display_enabled && touch_enabled && touch_ready) {
      uint16_t x, y;
      if (board::touch_read(x, y) == board::TouchSample::Down) {
        char line[112]{};
        int count = snprintf(line, sizeof(line), "PIKOO_TOUCH %u %u\n", x, y);
        const auto rotation = board::lcd147::rotation();
        if (const auto point = board::lcd147::map_touch(rotation, x, y)) {
          const auto action = board::lcd147::touch_action(
              board::lcd147::panel(rotation), board::lcd147::demo(), *point);
          count += snprintf(line + count, sizeof(line) - count,
                            "PIKOO_SCREEN_TOUCH %d %d action=%s\n", point->x, point->y,
                            action == board::lcd147::Action::Cancel ? "cancel" :
                            action == board::lcd147::Action::Shutter ? "shutter" :
                            action == board::lcd147::Action::Retake ? "retake" :
                            action == board::lcd147::Action::Send ? "send" : "none");
        }
        std::lock_guard<std::mutex> lock(usb_output_mutex);
        usb_serial_jtag_write_bytes(line, count, pdMS_TO_TICKS(100));
        watch_touch = false;
      }
    }
#endif
    uint8_t c;
    for (unsigned read = 0;
         usb_ok && read < 256 && usb_serial_jtag_read_bytes(&c, 1, 0) == 1; ++read) {
      const bool usb_safe = muted && !awake && visual_state == State::Muted;
      if (transfer != Transfer::None) {
        if (c == '\r' && payload.empty())
          continue;
        if (c == '\n') {
          bool ok = false;
          if (usb_safe && !too_long && now() <= transfer_deadline) {
            if (transfer == Transfer::Credentials)
              ok = pikoo::provision_agent(payload);
            else if (transfer == Transfer::Recover)
              ok = !family_ready && pikoo::recover_family_snapshot(payload);
            else {
              pikoo::FamilyStore imported(pikoo::write_family_snapshot);
              ok = pikoo::init_family_store(imported) &&
                   pikoo::import_family_snapshot(imported, payload);
            }
          }
          mbedtls_platform_zeroize(payload.data(), payload.size());
          payload.clear();
          transfer = Transfer::None;
          ESP_LOGI("pikoo", "agent usb result=%s",
                   ok ? "ok_reboot" : "rejected");
        } else if (c != '\r') {
          const auto limit = transfer == Transfer::Credentials
                                 ? pikoo::AgentConfig::Limit
                                 : pikoo::FamilyStore::Capacity;
          if (payload.size() < limit && now() <= transfer_deadline && usb_safe)
            payload.push_back(char(c));
          else
            too_long = true;
        }
        continue;
      }
      if (c == '\r' || c == '\n') {
        if (command_overflow) {
          command_overflow = false;
          used = 0;
          continue;
        }
        command[used] = 0;
        int requested_db = 0;
        if (!strncmp(command, "body ", 5)) {
          auto request = pikoo::parse(command + 5);
          auto name = pikoo::text(request.get(), "tool");
          auto args = pikoo::field(request.get(), "arguments");
          if (name.rfind("body_", 0) == 0 && args)
            queue_body(name, pikoo::json(args),
                       pikoo::text(request.get(), "id"));
          else
            ESP_LOGW("body", "invalid_usb_request");
        } else if (!strcmp(command, "session trace")) {
          history.dump([](const pikoo::diagnostic::Entry &e) {
            char line[180];
            const auto size = snprintf(line, sizeof line, "PIKOO_SESSION {\"boot\":%u,\"session\":%u,\"ms\":%llu,"
                   "\"event\":\"%s\",\"value\":%d}\n", unsigned(boot_id),
                   unsigned(e.session), (unsigned long long)e.at, e.event, e.value);
            if (size > 0 && size < int(sizeof line)) {
              std::lock_guard<std::mutex> lock(usb_output_mutex);
              usb_serial_jtag_write_bytes(line, size, pdMS_TO_TICKS(10));
            }
          });
        } else if (!strcmp(command, "status")) {
          diagnostics();
          report_extensions();
        } else if (!strncmp(command, "extension ", 10)) {
          setting_extension(command + 10);
#if PIKOO_HAS_BUTTON
        } else if (!strcmp(command, "button check")) {
          if (!button_ready || !button_enabled || awake || wakes.pending()) {
            printf("PIKOO_BUTTON check=%s\n", !button_enabled ? "disabled" :
                   !button_ready ? "unavailable" : "busy");
          } else {
            button = pikoo::Button(pikoo::hardware::ShutterButton);
            watch_button_until = now() + 15000;
            suppress_button = true;
            have_button_level = false;
            watched_error = ESP_OK;
            printf("PIKOO_BUTTON check=armed duration_ms=15000\n");
          }
        } else if (!strcmp(command, "button check off")) {
          watch_button_until = 0;
          printf("PIKOO_BUTTON check=off\n");
#endif
#if PIKOO_HAS_RGB
        } else if (!strcmp(command, "rgb status")) {
          report_rgb();
        } else if (!strncmp(command, "rgb test ", 9)) {
          const std::string_view effect(command + 9);
          if (effect == "off" ||
              (rgb_ready && rgb_enabled && !awake && !wakes.pending() &&
               !board::microphone_active() && board::speaker_level() == 0)) {
            if (!board::rgb::test(effect, now()))
              ESP_LOGW("rgb", "Unknown effect");
          } else {
            ESP_LOGW("rgb", "RGB test requires an enabled idle ring");
          }
#endif
        } else if (usb_safe && !strcmp(command,"agent capabilities")) {
          queue_body("usb_caps","{}");
        } else if (usb_safe && !strcmp(command,"agent state")) {
          queue_body("usb_state","{}");
        } else if (usb_safe && !strncmp(command, "agent memory ", 13)) {
          queue_body("usb_memory", command + 13);
        } else if (usb_safe && !strncmp(command, "agent ask ", 10)) {
          queue_body("usb_ask", command + 10);
        } else if (PIKOO_DRIVER_JD9853 && display_ready && display_enabled &&
                   !strcmp(command, "display sample")) {
          board::display_sample();
#if PIKOO_DRIVER_JD9853
        } else if (display_ready && display_enabled &&
                   !strcmp(command, "display review")) {
          board::lcd147::show_demo(board::lcd147::Screen::Review);
#endif
        } else if (PIKOO_HAS_TOUCH && touch_ready && touch_enabled &&
                   !strcmp(command, "touch check")) {
          watch_touch = true;
          ESP_LOGI("display", "touch check armed");
        } else if (usb_safe && (!strcmp(command, "agent provision") ||
                                !strcmp(command, "agent import") ||
                                (!family_ready && !strcmp(command, "agent recover")))) {
          transfer = !strcmp(command, "agent provision") ? Transfer::Credentials
                     : !strcmp(command, "agent recover") ? Transfer::Recover
                                                        : Transfer::Import;
          too_long = false;
          transfer_deadline = now() + 30000;
          ESP_LOGI("pikoo", "agent usb ready");
        } else if (usb_safe && !strcmp(command, "agent reboot")) {
          ESP_LOGI("pikoo", "agent usb result=ok_reboot");
          vTaskDelay(pdMS_TO_TICKS(200));
          esp_restart();
        } else if (usb_safe && !strcmp(command, "agent export")) {
          pikoo::FamilyStore exported(pikoo::write_family_snapshot);
          if (pikoo::init_family_store(exported)) {
            auto snapshot = exported.snapshot();
            printf("PIKOO_AGENT_SNAPSHOT %s\n", snapshot.c_str());
          } else
            ESP_LOGI("pikoo", "agent usb result=rejected");
        } else if (usb_safe && !strcmp(command, "agent forget")) {
          const bool ok = pikoo::forget_agent_credentials();
          ESP_LOGI("pikoo", "agent usb result=%s",
                   ok ? "ok_reboot" : "rejected");
        } else if (!strcmp(command, "eyes freeze")) {
          display_pause_until = now() + 120000;
          ESP_LOGI("diag", "eyes_frozen=1 duration_ms=120000");
        } else if (!strcmp(command, "eyes resume")) {
          display_pause_until = 0;
          ESP_LOGI("diag", "eyes_frozen=0");
        }
        // Enter only after the session task has published a fully muted state,
        // so a concurrent wake cannot race the test's network-isolation gate.
        else if (!strcmp(command, "wake test on") && wake_enabled && muted &&
                 !awake && !uploading && visual_state == State::Muted
#if PIKOO_CAMERA_COMPANION
                 && !round_network && round_policy.phase() == RoundPhase::Standby
#endif
                 ) {
          wake_test_until_ms = now() + 300000;
          ++stream_epoch;
          wakes.reset();
        } else if (!strcmp(command, "wake test off")) {
          ++stream_epoch;
          wakes.reset();
          quiet_until = now() + 500;
          wake_test_until_ms = 0;
        }
        else if (!strcmp(command, "tx hold") && uploading)
          tx_hold_requested = true;
        else if (!strcmp(command, "wake trace") && wake_enabled &&
                 visual_state == State::Idle && !muted)
          wake_trace_start();
        else if (!strcmp(command, "wake capture") && wake_enabled &&
                 visual_state == State::Idle && !muted)
          wake_capture_start();
        else if (!strcmp(command, "wake"))
          post_wake({Source::USB, stream_epoch, now()});
        else if (!strcmp(command, "stop")) {
          board::silence();
          cancel_request = true;
        } else if (!strcmp(command, "end")) {
          board::silence();
          gate_off();
          finish_request = true;
          stop_request = true;
        } else if (!strcmp(command, "mute")) {
          mute_capture();
          board::silence();
          stop_request = true;
        } else if (!strcmp(command, "unmute")) {
          if (session_started && audio_ready && agent_ready) {
            muted = false;
            sync_capture();
            stop_request = true;
          }
        } else if (!strcmp(command, "tone") && audio_ready && audio_enabled &&
                   visual_state == State::Idle && now() - last_tone > 5000) {
          last_tone = now();
          diagnostic_tone = true;
        } else if (!strcmp(command, "volume low"))
          queue_body("body_set_audio", "{\"mode\":\"gain_db\",\"value\":-36}");
        else if (!strcmp(command, "volume normal"))
          queue_body("body_set_audio", "{\"mode\":\"gain_db\",\"value\":-24}");
        else if (!strcmp(command, "volume higher"))
          queue_body("body_set_audio", "{\"mode\":\"gain_db\",\"value\":-12}");
        else if (!strcmp(command, "volume louder"))
          queue_body("body_set_audio", "{\"mode\":\"gain_db\",\"value\":-6}");
        else if (!strcmp(command, "volume full"))
          queue_body("body_set_audio", "{\"mode\":\"gain_db\",\"value\":0}");
        else if (pikoo::volume_command(command, requested_db)) {
          queue_body("body_set_audio",
                     "{\"mode\":\"gain_db\",\"value\":" + std::to_string(requested_db) + "}");
        } else if (((PIKOO_DRIVER_GC9A01 || PIKOO_DRIVER_JD9853) &&
                    (!strcmp(command, "rotate 90") || !strcmp(command, "rotate 270"))) ||
                   (PIKOO_DRIVER_JD9853 && (!strcmp(command, "rotate 0") ||
                                          !strcmp(command, "rotate 180")))) {
          int angle = atoi(command + 7);
          board::display_rotation(angle);
          nvs_handle_t n;
          if (nvs_open("pikoo", NVS_READWRITE, &n) == ESP_OK) {
            nvs_set_i32(n, "rotation", angle);
            nvs_commit(n);
            nvs_close(n);
          }
        }
        used = 0;
      } else if (used < sizeof(command) - 1 && !command_overflow)
        command[used++] = c;
      else
        command_overflow = true;
    }
    if (now() - report >= 10000) {
      report = now();
      diagnostics();
    }
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}
[[maybe_unused]] void sender_task(void *) {
  pikoo::LiveUpload24k upsample;
  uint32_t resample_epoch = UINT32_MAX;
  std::vector<int16_t> upsampled(
      agent_config.audio_rate == 24000 ? upload_samples * 3 / 2 : 0);
#if PIKOO_CAMERA_COMPANION
  const auto silent_audio = [&] {
    const std::array<int16_t, upload_samples * 3 / 2> silence{};
    auto message = pikoo::object();
    cJSON_AddStringToObject(message.get(), "type", "session.input_audio.append");
    const auto pcm = encode(silence.data(),
                            (agent_config.audio_rate * 40 / 1000) * sizeof(int16_t));
    cJSON_AddStringToObject(message.get(), "audio", pcm.c_str());
    return pikoo::json(message.get());
  }();
  uint64_t next_silence = 0;
#endif
  while (true) {
    health.sender.beat(now());
    // Explicit USB-only fault injection. Never enabled by normal interaction.
    if (tx_hold_requested.exchange(false) && tx_enabled) {
      ++tx_holds;
      ESP_LOGI("diag", "controlled TX hold begin ms=1500");
      vTaskDelay(pdMS_TO_TICKS(1500));
      ESP_LOGI("diag", "controlled TX hold end");
    }
    // Control/cancel/heartbeat events precede the next microphone packet.
    for (int i = 0; i < 2; ++i) {
      ControlMessage message;
      {
        std::lock_guard<std::mutex> lock(tx_mutex);
        if (control_queue.empty())
          break;
        message = std::move(control_queue.front());
        control_queue.pop_front();
      }
      send_wire(message.json, message.connection, UINT32_MAX, 0, false, message.greeting);
    }
#if PIKOO_CAMERA_COMPANION
    if (narration != Narration::None && !uploading && now() >= next_silence) {
      if (send_wire(silent_audio, connection_epoch.load(), UINT32_MAX, 0, true)) {
#if PIKOO_HAS_CAMERA
        if (narration == Narration::Photo)
          ++photo_silence_frames;
#endif
      }
      next_silence = now() + 40;
    }
#endif
    Upload u;
    if (tx_enabled && uploading &&
        xQueueReceive(upload_queue, &u, 0) == pdTRUE &&
        u.epoch == stream_epoch) {
      const auto connection = connection_epoch.load();
      auto o = event("session.input_audio.append");
      const int16_t *pcm = u.pcm;
      size_t samples = u.count;
      if (agent_config.audio_rate == 24000) {
        if (resample_epoch != u.epoch) {
          upsample.reset();
          resample_epoch = u.epoch;
        }
        samples = upsample.convert(u.pcm, u.count, upsampled.data());
        if (!samples) {
          fail_queue(4);
          continue;
        }
        pcm = upsampled.data();
      }
      auto audio = encode(pcm, samples * 2);
      cJSON_AddStringToObject(o, "audio", audio.c_str());
      send_wire(stringify(o), connection, u.epoch, u.count);
    }
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}
#if PIKOO_CAMERA_COMPANION
void conversation_press(uint64_t at, Wake cause) {
#if PIKOO_HAS_CAMERA
  const auto stage = photo_flow.stage();
  if (stage == PhotoStage::Review || stage == PhotoStage::Sending ||
      stage == PhotoStage::Capture) {
    resume_after_photo(at);
    return;
  }
  if (stage == PhotoStage::Preview && round_policy.phase() == RoundPhase::Photo) {
    if (!muted && audio_enabled && agent_ready) {
      photo_cold_start = false;
      round_connect(RoundPrompt::Ringback, at, cause);
    }
    return;
  }
  if (stage == PhotoStage::Answer && voice_connected)
    reset_photo();
#endif
  switch (round_policy.phase()) {
  case RoundPhase::Standby:
  case RoundPhase::Offline:
    if (!muted && audio_enabled && agent_ready)
      round_connect(RoundPrompt::Ringback, at, cause);
    else
      rgb_failure();
    break;
  case RoundPhase::Connecting:
  case RoundPhase::Connected:
    history.finish(at, "K2_cancel");
    round_standby();
    break;
  case RoundPhase::Chat:
  case RoundPhase::Photo:
  case RoundPhase::Greeting:
  case RoundPhase::Farewell:
    if (voice_connected && !muted && !net_down && !overflow) {
      if (round_policy.phase() == RoundPhase::Greeting && !round_policy.received()) {
        history.finish(at, "K2_cancel");
        round_standby();
        break;
      }
      if (round_policy.phase() != RoundPhase::Chat || session.state == State::Speaking ||
          (local_audio_at && at >= local_audio_at && at - local_audio_at < 900) ||
          board::speaker_level() > .003f || backend.busy() || agent.working())
        agent.interrupt(at);
      start_listening();
    }
    break;
  default: break;
  }
}
#endif
void session_task(void *) {
  uint32_t usb_memory_counter = 0;
#if PIKOO_CAMERA_COMPANION
  std::string deferred_usb_ask;
  uint64_t usb_join_until = 0;
  bool usb_link = false;
  if (journal.automatic && !muted)
    round_connect(RoundPrompt::Ringback, now(), {Source::Power, stream_epoch, now()});
  else
    round_standby();
#endif
  while (true) {
    ++session_steps;
    const auto check_at = now();
    health.session.beat(check_at);
    if (active && voice_connected && !net_down) {
      if (const auto reason = health.voice_stall(check_at)) {
        history.finish(check_at, reason);
        uploading = false;
        net_down = true;
      }
    }
#if PIKOO_HAS_DISPLAY
    if (display_ready && health.display.late(check_at, 2500)) {
      // Do not try to acquire locks owned by a stuck display task.
      display_ready = module_seen = touch_ready = false;
      panel_health = Health::Fault;
      health.fail(TaskHealth::Display);
      history.note(check_at, "display_stall");
    }
#endif
#if PIKOO_HAS_CAMERA
    if (camera_worker && (photo_flow.stage() == PhotoStage::Capture ||
                          photo_flow.stage() == PhotoStage::Preview) &&
        !pikoo::camera::progressing(check_at)) {
      camera_worker = false;
      health.fail(TaskHealth::Camera);
      history.note(check_at, "camera_stall");
    }
#endif
#if PIKOO_CAMERA_COMPANION
    if (audio_ready) journal.tick(now());
#endif
    const auto expiry = wake_test_until_ms.load();
    if (expiry && now() >= expiry) {
      wake_test_until_ms = 0;
      ++stream_epoch;
      wakes.reset();
      quiet_until = now() + 500;
    }
    const bool disconnected = network_lost.exchange(false);
    if (disconnected) {
      backend.network_unavailable();
      cancel_backend();
    }
    if (tone_complete.exchange(false) && active && session.ready && !muted &&
        capture_active && board::microphone_active() &&
#if PIKOO_CAMERA_COMPANION
        round_policy.phase() == RoundPhase::Chat &&
#endif
        !interaction.closing())
      uploading = true;
    if (stop_request.exchange(false)) {
#if PIKOO_CAMERA_COMPANION
      if (!deferred_usb_ask.empty())
        printf("PIKOO_AGENT_REPLY {\"error\":\"unavailable\"}\n");
      deferred_usb_ask.clear();
      usb_link = false;
      round_standby();
#else
      end_socket();
      interaction.reset();
#endif
      if (finish_request.exchange(false)) {
        if (agent_ready)
          family.clear_context();
      }
      muted ? session.mute() : session.stop();
      next_retry = 0;
    }

#if PIKOO_CAMERA_COMPANION
    if (voice_exit.exchange(false)) {
      wakes.reset();
      cancel_request = false;
      const bool ending = round_policy.phase() != RoundPhase::Standby;
      history.finish(now(), "K2_exit");
      cancel_backend();
      round_standby();
      if (ending) {
        if (agent_ready)
          family.clear_context();
        if (audio_ready && audio_enabled && !muted)
          request_prompt(RoundPrompt::End);
      }
    } else if (const auto wake = wakes.take(stream_epoch, now(), muted || stop_request ||
                                            local_wake_test())) {
      if (wake.source == Source::K2)
        conversation_press(now(), wake);
      else if (round_policy.phase() == RoundPhase::Standby &&
               (wake.source != Source::Keyword || local_wake_capture()))
        round_connect(RoundPrompt::Ringback, now(), wake);
    }
#if PIKOO_HAS_CAMERA
    tick_photo(now(), disconnected);
#else
    if (photo_press.exchange(false)) {
      const auto at = now();
      {
        camera_button_feedback_until = at + 2200;
#if PIKOO_DRIVER_JD9853
        board::lcd147::show_demo(board::lcd147::Screen::Status);
#endif
        rgb_failure();
      }
    }
#endif
    if (cancel_request.exchange(false) && round_policy.phase() == RoundPhase::Chat)
      agent.interrupt(now());
    const auto at = now();
    switch (round_policy.tick(at, {prompt_pending(), prompt_played == prompt_request,
                                   net_down, voice_connected, active,
                                   round_network && wifi_enabled && agent_ready && audio_ready,
                                   network_ready() && time(nullptr) >= 1700000000,
                                   narration_drained(at)})) {
    case RoundAction::Ringback:
      request_prompt(RoundPrompt::Ringback);
      break;
    case RoundAction::OpenLive:
      begin(false);
      break;
    case RoundAction::Listen:
      start_listening();
      break;
    case RoundAction::Offline:
      round_offline(at);
      break;
    case RoundAction::Greet:
      start_narration(Narration::Greeting, at);
      break;
    case RoundAction::Standby:
      round_standby();
      break;
    default:
      break;
    }
#else
    if (const auto wake = wakes.take(stream_epoch, now(), muted || active || stop_request ||
                                     local_wake_test() || session.state == State::AuthError)) {
      history.begin(wake);
      next_retry = 0;
      if(screen_sleep.exchange(false) && display_ready && display_enabled) board::display_enable(true);
      interaction.wake();
      begin();
    }
    if (cancel_request.exchange(false) && active)
      begin();
#endif
    if (net_open.exchange(false)) {
#if PIKOO_HAS_CAMERA
      const bool photo_controls = photo_screen_ready();
#else
      constexpr bool photo_controls = false;
#endif
      agent.start(now(), interaction.greeting_pending(), agent_config.audio_rate,
                  photo_controls
#if PIKOO_HAS_CAMERA
                  , photo_snapshot().answer
#endif
      );
    }
    if (overflow.exchange(false) && active) {
      net_down = true;
      ESP_LOGW("pikoo", "bounded queue overflow reason=%d send_us=%lu queue=%u",
               overflow_reason.load(), (unsigned long)send_last_us.load(),
               unsigned(upload_queue ? uxQueueMessagesWaiting(upload_queue) : 0));
    }
    if (net_down.exchange(false) && active) {
#if PIKOO_CAMERA_COMPANION
      if (round_policy.phase() == RoundPhase::Farewell)
        round_standby();
      else
        round_offline(now());
#else
      int code = close_code;
      bool farewell = interaction.closing();
      end_socket();
      session.ready = false;
      if (!farewell)
        rgb_failure();
      if (farewell) {
        interaction.reset();
        session.stop();
        next_retry = 0;
        ESP_LOGI("pikoo", "farewell disconnected; standby");
      } else if (code == 4003)
        session.state = State::AuthError;
      else {
        session.state = State::Offline;
        next_retry = now() +
                     (code == 429 ? 60000
                                  : std::min<unsigned>(
                                        30000, 1000u << std::min<unsigned>(
                                                   retries++, 5))) +
                     esp_random() % 500;
      }
#endif
    }
    if (next_retry && now() >= next_retry && network_ready() && !muted) {
      next_retry = 0;
      begin();
    }
    if (active && session.ready && now() - connecting_at > 30000)
      retries = 0;
    if (active && session.state == State::Connecting &&
        now() - connecting_at > 30000)
      net_down = true;
    // A burst of downstream speech must not postpone microphone upload until
    // the entire receive backlog has been decoded.
    std::string message;
    pikoo::pump_bounded(
        2,
        [&] {
          std::lock_guard<std::mutex> lock(in_mutex);
          if (incoming.empty())
            return false;
          message = std::move(incoming.front());
          incoming.pop_front();
          return true;
        },
        [&] {
          auto started = esp_timer_get_time();
          agent.receive(message, now());
          receive_max_us = std::max(receive_max_us.load(),
                                    uint32_t(esp_timer_get_time() - started));
        });
    {
      std::deque<std::string> receipts;
      {
        std::lock_guard<std::mutex> lock(out_mutex);
        receipts.swap(outgoing);
      }
      for (auto &s : receipts) {
        auto r = cJSON_Parse(s.c_str());
        if (r) {
          cJSON_Delete(r);
          session.last_activity = now();
        }
      }
    }
    session.last_activity = std::max(session.last_activity, speech_at.load());
    if (session.ready && uploading && !net_down
#if PIKOO_CAMERA_COMPANION
        && round_policy.phase() == RoundPhase::Chat
#endif
        )
      session.state =
          board::output_level() > .003f ? State::Speaking : State::Listening;
    {
      std::deque<pikoo::HttpResult> results;
      {
        std::lock_guard<std::mutex> lock(backend_mutex);
        results.swap(backend_results);
      }
      for (const auto &result : results)
        backend.complete(result, now());
    }
    {
      std::deque<BodyRequest> requests;
      {
        std::lock_guard<std::mutex> lock(body_queue_mutex);
        requests.swap(body_queue);
      }
#if PIKOO_CAMERA_COMPANION
      if (!deferred_usb_ask.empty()) {
        if (now() >= usb_join_until || !muted || round_policy.phase() != RoundPhase::Standby) {
          deferred_usb_ask.clear();
          printf("PIKOO_AGENT_REPLY {\"error\":\"unavailable\"}\n");
        } else if (network_ready() && time(nullptr) >= 1700000000) {
          requests.push_front({"usb_ask", std::move(deferred_usb_ask), {}});
          deferred_usb_ask.clear();
        }
      }
#endif
      for (const auto &r : requests) {
        if(r.name=="usb_caps" || r.name=="usb_state") {
          if(muted && !awake) printf("PIKOO_DEVICE %s\n",(r.name=="usb_caps"?plugin_runtime.capabilities.snapshot():device_status()).c_str());
        } else if (r.name == "usb_memory") {
          if (family_ready && muted && !awake) {
            auto id = "usb-" + std::to_string(boot_id) + "-" +
                      std::to_string(++usb_memory_counter);
            auto req=pikoo::parse(r.args);
            auto tool=pikoo::text(req.get(),"tool");
            auto result = tool.rfind("memory_", 0) == 0
                              ? family.call(id, tool, r.args)
                              : R"({"error":"unknown_tool"})";
            printf("PIKOO_AGENT_MEMORY %s\n", result.c_str());
          } else
            printf("PIKOO_AGENT_MEMORY {\"error\":\"unavailable\"}\n");
        } else if (r.name == "body_probe" || r.name == "usb_ask") {
          if (local_wake_test() || !backend_handle) continue;
          bool usb = r.name == "usb_ask";
#if PIKOO_CAMERA_COMPANION
          if (usb && agent_ready && !agent_config.llm.url.empty() && muted &&
              round_policy.phase() == RoundPhase::Standby && wifi_enabled &&
              !agent_config.ssid.empty() && !backend.busy() &&
              (!network_ready() || time(nullptr) < 1700000000)) {
            if (deferred_usb_ask.empty()) {
              deferred_usb_ask = r.args;
              usb_join_until = now() + pikoo::camera_companion::Inactivity::ConnectMs;
              usb_link = true;
              set_round_network(true);
            } else {
              printf("PIKOO_AGENT_REPLY {\"error\":\"unavailable\"}\n");
            }
            continue;
          }
#endif
          if (usb && (!agent_ready || agent_config.llm.url.empty() || !muted ||
                      awake || !network_ready() || time(nullptr) < 1700000000 ||
                      backend.busy())) {
            printf("PIKOO_AGENT_REPLY {\"error\":\"unavailable\"}\n");
            continue;
          }
          auto a = pikoo::parse(r.args);
          auto phrase = usb ? r.args : pikoo::text(a.get(), "text");
          if (!phrase.empty() && phrase.size() < 256) {
            auto history = pikoo::Json(cJSON_CreateArray(), cJSON_Delete);
            auto turn = pikoo::object();
            cJSON_AddStringToObject(turn.get(), "role", "user");
            auto content = cJSON_AddArrayToObject(turn.get(), "content");
            auto part = cJSON_CreateObject();
            cJSON_AddStringToObject(part, "type", "input_text");
            cJSON_AddStringToObject(part, "text", phrase.c_str());
            cJSON_AddItemToArray(content, part);
            cJSON_AddItemToArray(history.get(), turn.release());
            backend.start(std::string(usb ? "usb-agent-" : "usb-body-probe-") +
                              std::to_string(now()),
                          pikoo::json(history.get()), now());
          } else if (usb)
            printf("PIKOO_AGENT_REPLY {\"error\":\"invalid_input\"}\n");
        } else {
          auto result = execute_body(r.id, r.name, r.args, now());
          usb_body_reply(result);
        }
      }
    }
    tick_device_action(now());
    backend.tick(now());
#if PIKOO_CAMERA_COMPANION
    if (usb_link && deferred_usb_ask.empty() && !backend.busy()) {
      usb_link = false;
      if (round_policy.phase() == RoundPhase::Standby)
        set_round_network(false);
    }
#endif
    backend_token = backend.token();
    backend_scope = backend.scope();
    bool playing;
    {
      std::lock_guard<std::mutex> l(play_mutex);
      playing = playback.in_flight() &&
                ((local_audio_at && now() - local_audio_at < 2000) ||
                 board::output_level() > .003f);
    }
    if (!continuous_audio && session.ready && !playing &&
        session.state == State::Speaking) {
      session.state = State::Listening;
    }
    if (active) {
      agent.tick(now());
#if PIKOO_CAMERA_COMPANION
      if (round_policy.phase() == RoundPhase::Chat) {
        const auto at = now();
        if (agent.farewell_due(at, playing))
          round_standby();
#if PIKOO_HAS_CAMERA
        else if (photo_flow.stage() == PhotoStage::Preview)
          round_policy.listen(at);
#endif
        else if (round_policy.idle_due(at, agent.last_addressed_at(), playing,
                                      backend.busy() || agent.working(),
                                      agent.recent_input(at)))
          round_retire(at);
      }
#else
      if (agent.sleep_due(now(), playing)) {
        end_socket();
        interaction.reset();
        next_retry = 0;
        session.stop();
      }
#endif
    }
    publish_state();
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
void initialize_device_id() {
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  char id[48];
  snprintf(id, sizeof(id), "pikoo-%02x%02x%02x%02x%02x%02x", mac[0], mac[1],
           mac[2], mac[3], mac[4], mac[5]);
  device_id = id;
}
#if PIKOO_HAS_AUDIO
void start_audio() {
  if (board::audio_init(false) != ESP_OK)
    return;
  auto afe_config =
      afe_config_init("MR", nullptr, AFE_TYPE_FD, AFE_MODE_LOW_COST);
  if (!afe_config)
    return;
  afe_config->wakenet_init = false;
  afe_config->vad_model_name = nullptr;
  afe_config->vad_init = true;
  afe_config->aec_init = true;
  afe_config->aec_mode = AEC_MODE_FD_LOW_COST;
  afe_config->vad_mute_playback = false;
  // FD already performs nonlinear echo suppression. An additional WebRTC NS
  // stage is discouraged by ESP-SR's config check for recognition input.
  afe_config->ns_init = false;
  afe_config->afe_ns_mode = AFE_NS_MODE_WEBRTC;
  afe_config->memory_alloc_mode = AFE_MEMORY_ALLOC_MORE_PSRAM;
  afe_config->afe_perferred_core = 0;
  afe_config->afe_perferred_priority = 7;
  ESP_LOGI("pikoo", "AEC type=%d mode=%d filter=%d nlp=%d",
           int(afe_config->afe_type), int(afe_config->aec_mode),
           afe_config->aec_filter_length, int(afe_config->aec_nlp_level));
  afe = esp_afe_handle_from_config(afe_config);
  afe_data = afe ? afe->create_from_config(afe_config) : nullptr;
  afe_config_free(afe_config);
  if (!afe_data || afe->get_feed_chunksize(afe_data) <= 0 ||
      afe->get_feed_chunksize(afe_data) > 512 || afe->get_feed_channel_num(afe_data) != 2)
    return;
  ESP_LOGI("pikoo", "AFE feed=%d fetch=%d channels=%d",
           afe->get_feed_chunksize(afe_data),
           afe->get_fetch_chunksize(afe_data),
           afe->get_feed_channel_num(afe_data));
  // Allocate the core workers before optional models or displays.
  // All workers wait at a startup barrier until every handle is valid.
  const auto launch = [](TaskFunction_t run, const char *name, uint32_t stack,
                         int priority, TaskHandle_t *handle, int core) {
    return xTaskCreatePinnedToCore([](void *arg) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      reinterpret_cast<TaskFunction_t>(arg)(nullptr);
    }, name, stack, reinterpret_cast<void *>(run), priority, handle, core) == pdPASS;
  };
  if (!launch(capture_task, "capture", 8192, 8, &capture_handle, 0) ||
      !launch(processing_task, "audio-process", 12288, 6, &process_handle, 1) ||
      !launch(playback_task, "playback", 8192, 6, &playback_handle, 1) ||
      !launch(sender_task, "sender", 8192, 5, &sender_handle, 1)) {
    for (auto h : {capture_handle, process_handle, playback_handle, sender_handle})
      if (h) vTaskDelete(h);
    capture_handle = process_handle = playback_handle = sender_handle = nullptr;
    return;
  }
  wake_ready = PIKOO_HAS_WAKE && wake_queue && wake_init();
  if (PIKOO_HAS_WAKE && !wake_ready)
    history.note(now(), "wake_unavailable");
  audio_ready = true;
  if (!sync_capture()) history.note(now(), "microphone_init");
  for (auto h : {capture_handle, process_handle, playback_handle, sender_handle})
    xTaskNotifyGive(h);
}
#endif
} // namespace
extern "C" void app_main() {
  // Keep decoded audio and graphics allocations out of scarce internal RAM.
  heap_caps_malloc_extmem_enable(512);
  // cJSON nodes are smaller than the general external-allocation threshold.
  // Keep backend response trees out of the internal heap needed by Wi-Fi,
  // TLS and audio DMA. Install once, before any application task starts;
  // heap_caps_free also accepts objects allocated before these hooks.
  cJSON_Hooks json_hooks{[](size_t size) -> void * {
                           return heap_caps_malloc_prefer(
                               size, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT,
                               MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
                         },
                         heap_caps_free};
  cJSON_InitHooks(&json_hooks);
  vTaskPrioritySet(nullptr, 5);
  if (nvs_flash_init() != ESP_OK) health.fail(TaskHealth::Storage);
  // FreeRTOS dynamic queue storage uses internal RAM, even when ordinary
  // malloc prefers PSRAM. Reserve internal RAM for Wi-Fi/TLS and DMA instead.
  static StaticQueue_t upload_queue_state;
  auto upload_storage = static_cast<uint8_t *>(heap_caps_malloc(
      upload_slots * sizeof(Upload), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (upload_storage)
    upload_queue = xQueueCreateStatic(upload_slots, sizeof(Upload),
                                    upload_storage, &upload_queue_state);
  if (PIKOO_HAS_WAKE)
    wake_queue = xQueueCreate(PIKOO_CAMERA_COMPANION ? 8 : 4, sizeof(LocalWakeAudio));
  if (!upload_queue) health.fail(TaskHealth::UploadQueue);
  if (PIKOO_HAS_WAKE && !wake_queue) health.fail(TaskHealth::WakeQueue);
  boot_id = esp_random();
  history.note(now(), "boot", int(esp_reset_reason()));
#if PIKOO_CAMERA_COMPANION
  journal.start(esp_reset_reason() == ESP_RST_POWERON);
  if (!journal.automatic) history.note(now(), "boot_standby");
#endif
  family_ready = pikoo::init_family_store(family);
  agent_ready = pikoo::load_agent_config(agent_config);
  load_extensions();
  if (!agent_ready || !PIKOO_HAS_AUDIO || agent_config.live.url.empty()) muted = true;
#if PIKOO_HAS_VOLUME
  board::gain_ceiling = agent_config.max_volume_db;
#endif
#if PIKOO_HAS_AUDIO
  if (upload_queue) start_audio();
  if (!audio_ready) {
    health.fail(TaskHealth::Audio);
    muted = true;
    history.note(now(), "audio_init_failed");
  }
#endif
#if PIKOO_HAS_BUTTON
  button_ready = board::user_button_init() == ESP_OK;
#if PIKOO_CAMERA_COMPANION
  camera_key_ready = button_ready && pikoo::hardware::ShutterButton;
  conversation_key_ready = board::user_button_init(board::Key::Conversation) == ESP_OK;
  button_ready = button_ready || conversation_key_ready;
#endif
#endif
#if PIKOO_HAS_DISPLAY
#if PIKOO_HAS_TOUCH && PIKOO_DRIVER_JD9853
  for (unsigned attempt = 0; attempt < 3 && !touch_ready; ++attempt) {
    if (attempt) vTaskDelay(pdMS_TO_TICKS(40u << attempt));
    panel_health = Health::Recovering;
    touch_ready = board::touch_init() == ESP_OK;
  }
  module_seen = touch_ready.load();
  display_ready = module_seen && board::display_init() == ESP_OK;
  panel_health = !module_seen ? Health::Missing : display_ready ? Health::Ready : Health::Fault;
  if (!display_ready) touch_ready = false;
#else
  display_ready = board::display_init() == ESP_OK;
  panel_health = !display_ready ? Health::Fault :
                 PIKOO_DRIVER_JD9853 ? Health::Unprobed : Health::Ready;
#endif
  if (display_ready) {
    if (!display_enabled)
      board::display_enable(false);
    nvs_handle_t nvs;
    if (nvs_open("pikoo", NVS_READONLY, &nvs) == ESP_OK) {
      int32_t rotation = pikoo::hardware::Screen.rotation;
      nvs_get_i32(nvs, "rotation", &rotation);
      board::display_rotation(rotation);
      nvs_close(nvs);
    }
    health.display.beat(now());
    if (xTaskCreatePinnedToCore(graphics_task, "display", 8192, nullptr, 2, nullptr,
                                1) != pdPASS) {
      health.fail(TaskHealth::Display);
      display_ready = touch_ready = module_seen = false;
      panel_health = Health::Fault;
      board::display_enable(false);
    }
  }
#endif
#if PIKOO_HAS_TOUCH && !PIKOO_DRIVER_JD9853
  touch_ready = display_ready && board::touch_init() == ESP_OK;
#endif
#if PIKOO_HAS_CAMERA
  if (display_ready && module_seen) {
    camera_worker = pikoo::camera::start();
    if (!camera_worker) health.fail(TaskHealth::Camera);
  }
#endif
  esp_log_level_set("transport_ws", ESP_LOG_NONE);
  esp_log_level_set("websocket_client", ESP_LOG_NONE);
  if (muted) {
    muted = true;
    session.mute();
    publish_state();
  }
  initialize_device_id();
  agent.configure(agent_config);
  if (!plugin_runtime.configure(agent_config, family_ready,
                                pikoo::plugins::install_catalog, &agent)) {
    ESP_LOGE("agent", "Plugin registration failed, Agent disabled");
    agent_ready = false;
    muted = true;
    session.mute();
  }
  body.gain_ceiling=agent_config.max_volume_db;
  body.brightness_floor=5;
#if PIKOO_HAS_WIFI
  apply_wifi();
#endif
  {
    std::lock_guard<std::mutex> lock(body_mutex);
    body.initialize(board::volume_db(), board::brightness());
  }
  config_ready = agent_ready;
  if (agent_ready) {
    if (xTaskCreatePinnedToCore(backend_task, "backend", 12288, nullptr, 3,
                                &backend_handle, 1) != pdPASS) {
      backend_handle = nullptr;
      health.fail(TaskHealth::Backend);
    }
  } else
    ESP_LOGW("pikoo", "USB service configuration required; local memory "
                      "available if storage is healthy");
  session_started = xTaskCreatePinnedToCore(session_task, "session", 18432,
                       nullptr, 5, nullptr, 1) == pdPASS;
  if (!session_started) {
    health.fail(TaskHealth::Session);
    muted = true;
    gate_off();
    board::silence();
    session.mute();
    publish_state();
    history.note(now(), "session_init_failed");
  }
#if PIKOO_HAS_SD
  if (sd_enabled)
    ++sd_request;
  if (xTaskCreate(update_sd, "sd", 6144, nullptr, 2, &sd_worker) != pdPASS) {
    sd_worker = nullptr;
    health.fail(TaskHealth::Sd);
    sd_error = ESP_ERR_NO_MEM;
    sd_completed = sd_request.load();
  }
#endif
#if PIKOO_HAS_RGB
  rgb_ready = board::rgb::init() == ESP_OK;
  if (rgb_ready && xTaskCreate(rgb_task, "rgb", 3072, nullptr, 2, nullptr) != pdPASS)
    rgb_ready = false;
  if (!rgb_ready) health.fail(TaskHealth::Rgb);
#endif
  if (xTaskCreatePinnedToCore(controls_task, "controls", 8192, nullptr, 9, nullptr,
                              0) != pdPASS) {
    // The application task already has 12 KiB. Keep K2 and USB diagnostic
    // access alive even when a separate controls stack cannot be allocated.
    health.fail(TaskHealth::Controls);
    controls_task(nullptr);
  }
}
