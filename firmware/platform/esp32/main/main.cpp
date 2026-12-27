#include "pikoo_catalog.hpp"
#include <optional>
#include "session_trace.hpp"
#include "task_health.hpp"
#include "pikoo_resources.hpp"
#include "runtime_metrics.hpp"
#include "power_manager.hpp"
#if PIKOO_LIVE_VIDEO
#include "live_media_check.hpp"
#include "live_call.hpp"
#include "opening_audio.hpp"
#include "duplex_audio.hpp"
#include "esp_freertos_hooks.h"
#endif
#if PIKOO_HAS_VOLUME
#include "volume_extension.hpp"
#endif
#include "agent_http.hpp"
#if PIKOO_HAS_SD
#include "esp_random.h"
#include "pikoo_files.hpp"
#include "pikoo_policy.hpp"
#include "sdmmc.hpp"
#endif
#include "agent_storage.hpp"
#include "agent_tunnel.hpp"
#include "memory_transfer.hpp"
#if PIKOO_HAS_RGB
#include "ws2812.hpp"
#endif
#include "display.hpp"
#include "hardware_profile.hpp"
#if PIKOO_HAS_CAMERA
#include "ov5640.hpp"
#endif
#if PIKOO_HAS_BUTTON
#include "button_driver.hpp"
#endif
#if PIKOO_HAS_TOUCH
#include "touch_driver.hpp"
#endif
#if PIKOO_CAMERA_COMPANION
#include "camera_companion.hpp"
#if PIKOO_HAS_BUTTON
#include "pikoo_live_keys.hpp"
#endif
#include "boot_journal.hpp"
#endif
#include "board_audio.hpp"
#include "cJSON.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#if PIKOO_HAS_AUDIO
#include "esp_afe_sr_models.h"
#endif
#include "esp_attr.h"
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
#include "setup_code.hpp"
#endif
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "hal/usb_serial_jtag_ll.h"
#include "lwip/sockets.h"
#include "lwip/tcp.h"
#include "mbedtls/base64.h"
#include "mbedtls/platform_util.h"
#include "esp_memory_utils.h"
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
#include "pikoo_audio_frames.hpp"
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

#define PIKOO_MOMENTS (PIKOO_LIVE_VIDEO && PIKOO_HAS_SD && PIKOO_HAS_CAMERA && PIKOO_CAMERA_COMPANION)
#if PIKOO_MOMENTS
#include "live_snapshot.hpp"
#include "pikoo_photo_check.hpp"
#include "pikoo_photo_links.hpp"
#endif
#define PIKOO_LIBRARY                                                          \
  (PIKOO_HAS_SD && PIKOO_DRIVER_JD9853 && PIKOO_HAS_TOUCH &&                   \
   PIKOO_CAMERA_COMPANION)
// Statistics are written only from task context. Keep counters and the
// admission path internal, and put the cold sample history in external BSS
// on targets that support it. No ISR, flash critical section or DMA uses it.
namespace pikoo::runtime {
static EXT_RAM_BSS_ATTR Window::Samples session_bins{};
static EXT_RAM_BSS_ATTR Window::Samples key_bins{};
static EXT_RAM_BSS_ATTR Window::Samples stop_bins{};
Window session_us(session_bins), key_dispatch_us(key_bins), key_stop_us(stop_bins);
} // namespace pikoo::runtime

namespace {
// Diagnostics must never hold up a voice session when the USB reader is absent.
TaskHealth health;
// The heap failure callback may run in an ISR. This short critical
// section records only numeric evidence, without allocating or logging.
portMUX_TYPE allocation_mux = portMUX_INITIALIZER_UNLOCKED;
struct AllocationFailure {
  uint32_t dma_count, bytes, caps;
};
AllocationFailure allocation_failure{};
void IRAM_ATTR track_allocation_failure(size_t size, uint32_t caps, const char *) {
  portENTER_CRITICAL_SAFE(&allocation_mux);
  ++pikoo::runtime::alloc_errors;
  if (caps & MALLOC_CAP_DMA) ++allocation_failure.dma_count;
  allocation_failure.bytes = size;
  allocation_failure.caps = caps;
  portEXIT_CRITICAL_SAFE(&allocation_mux);
}
AllocationFailure last_allocation_failure() {
  portENTER_CRITICAL(&allocation_mux);
  const auto last = allocation_failure;
  portEXIT_CRITICAL(&allocation_mux);
  return last;
}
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
// Long status lines exceed the 2 KiB JTAG FIFO. Write bounded blocks through
// the same lock as the nonblocking log hook, away from the session task.
void usb_diagnostic_line(std::string line) {
  line.push_back('\n');
  std::lock_guard<std::mutex> lock(usb_output_mutex);
  for (size_t at = 0; at < line.size(); at += 512) {
    const int n = std::min<size_t>(512, line.size() - at);
    if (usb_serial_jtag_write_bytes(line.data() + at, n, pdMS_TO_TICKS(30)) != n)
      break;
  }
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
  return !family_ready;
});
std::atomic<bool> continuous_audio{false};
std::atomic<bool> voice_connected{false};
std::mutex play_mutex, in_mutex, tx_mutex, tx_io_mutex;
std::deque<std::string> incoming;
#if PIKOO_LIVE_VIDEO
static EXT_RAM_BSS_ATTR pikoo::live_media::PcmuInbox<> rtc_audio{};
static pikoo::live_media::Pcmu rtc_decoder; // Session only. No history crosses a call.
std::atomic<bool> rtc_enabled{false};
bool video_requested=false;
void finish_lens();
void start_lens(uint64_t);
void lens_tick(uint64_t);
void reset_photo();
std::atomic<uint32_t> rtc_lens{0};
void release_peer_budget();
bool rtc_frame(uint32_t,pikoo::live_media::VideoOutput&,uint32_t);
#endif
pikoo::PlaybackActivity playback_activity;
struct ControlMessage {
  uint32_t connection;
  std::string json;
  bool greeting = false, start = false, optional = false;
};
std::deque<ControlMessage> control_queue;
bool start_control = false; // session task only
bool opening_note = false, greeting_control = false; // session task only
std::atomic<bool> tx_enabled{false}, ws_established{false};
// Published by the WebSocket callback, consumed once by the session task.
std::atomic<uint64_t> net_open_at{0};
std::atomic<uint32_t> connection_epoch{0};
std::atomic<bool> tx_hold_requested{false};
std::atomic<uint32_t> session_steps{0}, tx_holds{0};
std::atomic<bool> uploading{false}, awake{false}, muted{false},
    stop_request{false}, cancel_request{false},
    net_down{false}, overflow{false}, tone_request{false},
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
pikoo::camera_companion::Opening opening;
std::atomic<uint32_t> live_quiet_ms{0}, live_idle_blockers{0};
std::atomic<bool> round_network{false};
std::atomic<bool> camera_key_ready{false}, library_key_ready{false}, call_key_ready{false};
#if PIKOO_DRIVER_JD9853
std::atomic<uint64_t> dim_at{0}, review_after{0}, calibrate_until{0},
    trace_until{0};
std::atomic<bool> reduced_light{false};
std::atomic<uint8_t> calibration_target{0};
std::atomic<char> pressed_control{0};
void page_changed();
void signal_display();
#endif
#if PIKOO_MOMENTS
pikoo::camera::Snapshots snapshots;
pikoo::PhotoLinks photo_links;
struct SnapshotStats {
  std::atomic<unsigned> queued{}, saved{}, failed{}, frame{}, latency{}, write_ms{};
  std::atomic<unsigned> linked{}, unlinked{}, waiting{}, uncertain{}, verified{};
  std::atomic<uint32_t> lens{};
  std::atomic<uint64_t> until{};
  std::atomic<board::lcd147::Mark> mark{board::lcd147::Mark::None};
  std::atomic<const char *> error{"none"};
  // Input and session update only these scalars under this lock. No card
  // access or other locks. Old receipts must not replace a newer result.
  std::mutex notice;
  uint32_t latest = 0;
  void show(uint32_t current, board::lcd147::Mark next, uint64_t at, const char *why,
            uint32_t token = 0, bool receipt = false) {
    std::lock_guard<std::mutex> guard(notice);
    if (receipt && token != latest) return;
    latest = token;
    lens = current;
    mark = next;
    error = why;
    until = at + 1400;
  }
} snapshot_stats;
#endif
std::atomic<uint32_t> call_generation{0};
std::atomic<bool> voice_exit{false}, keys_block_send{false};
std::atomic<const char *> last_key_action{"none"};
std::atomic<uint64_t> camera_hint_until{0};
// Live needs a clock even before opening the microphone. Only generated
// zero frames are permitted during connected cues, farewells and reading.
enum class Narration { None, Farewell, Reading };
#if PIKOO_LIBRARY
std::atomic<bool> album_open{false};
std::atomic<bool> shelf_open{false}, shelf_exit{false}, shelf_request{false};
std::atomic<bool> shelf_stop{false};
bool reader_pending();
bool start_reader();
void close_library();
#endif
std::atomic<Narration> narration{Narration::None};
std::atomic<uint32_t> live_greetings{0}, live_farewells{0};
uint64_t narration_at = 0;
#if !PIKOO_HAS_CAMERA
#endif
std::atomic<uint32_t> prompt_request{0}, prompt_complete{0}, prompt_played{0};
std::array<std::atomic<uint32_t>, unsigned(RoundPrompt::End) + 1> prompts_played{};

void kick_playback();
void request_prompt(RoundPrompt prompt) {
  const auto previous = prompt_request.load();
  prompt_request = ((previous & ~PromptMask) + PromptMask + 1) | unsigned(prompt);
  kick_playback();
}
bool prompt_pending() {
  const auto request = prompt_request.load();
  return (request & PromptMask) && request != prompt_complete.load();
}
#endif
#if PIKOO_WIFI_SETUP
std::atomic<bool> wifi_setup{false}, setup_request{false}, setup_exit{false};
std::atomic<uint64_t> usb_active_until{0};
std::mutex setup_interlock;
#endif
bool has_networks() {
#if PIKOO_HAS_WIFI
  return pikoo::wifi::count() != 0;
#else
  return false;
#endif
}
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
PanelRecovery panel_recovery;
void signal_session();
void display_fault() {
  panel_health = Health::Fault;
  display_ready = false;
  module_seen = false;
  touch_ready = false;
  board::lcd147::isolate_display();
  if (panel_recovery.request()) signal_display();
  signal_session();
}
#endif
#if PIKOO_HAS_CAMERA
static EXT_RAM_BSS_ATTR pikoo::runtime::Window::Samples preview_gap_bins{};
pikoo::runtime::Window preview_gap_us(preview_gap_bins);
#include "preview_state.inc"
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

std::atomic<uint64_t> wake_test_until_ms{0};
bool local_wake_capture() {
#if PIKOO_WIFI_SETUP
  if (wifi_setup) return false;
#endif
#if PIKOO_HAS_CAMERA
  if (camera_active) return false;
#endif
#if PIKOO_LIBRARY
  if (shelf_open)
    return false;
#endif
  if (local_tone_active || diagnostic_tone || uint64_t(esp_timer_get_time() / 1000) < quiet_until)
    return false;
  if (!audio_enabled || muted || !wake_ready || !wake_enabled)
    return false;
#if PIKOO_CAMERA_COMPANION
  return wake_test_until_ms != 0 && round_policy.phase() == RoundPhase::Standby && !prompt_pending();
#else
  return !awake;
#endif
}

[[maybe_unused]] void signal_audio();
bool sync_capture() {
  std::lock_guard<std::mutex> lock(capture_policy_mutex);
  if (audio_ready) {
#if PIKOO_WIFI_SETUP
    if (wifi_setup) return board::capture_enabled(false);
#endif
#if PIKOO_LIBRARY
    if (shelf_open && !album_open)
      return board::capture_enabled(false);
#endif
#if PIKOO_CAMERA_COMPANION
    const auto mode = pikoo::camera_companion::microphone(
        round_policy.phase(), muted || !audio_enabled || voice_exit,
        wake_test_until_ms != 0 && wake_ready && wake_enabled
#if PIKOO_HAS_CAMERA
            && !camera_active
#endif
#if PIKOO_LIBRARY
            && !shelf_open
#endif
        ,
        capture_active && network_ready());
    const auto ok = board::capture_enabled(mode != pikoo::camera_companion::Microphone::Off);
    if (ok && board::microphone_active()) signal_audio();
    return ok;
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
// These task-only objects are never DMA targets or accessed by an ISR.
// Preserve internal memory for codec and bus buffers on the video board.
#if PIKOO_LIVE_VIDEO
#define PIKOO_AGENT_BSS EXT_RAM_BSS_ATTR
#else
#define PIKOO_AGENT_BSS
#endif
PIKOO_AGENT_BSS pikoo::diagnostic::Trace history;
pikoo::diagnostic::Inbox wakes;
uint64_t now();
std::atomic<uint32_t> audio_queue_errors{0};
void fail_queue(int reason) {
  if (reason == 5 || reason == 8) ++audio_queue_errors;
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
  uint16_t count;
#if PIKOO_LIVE_VIDEO
  bool speech;
#endif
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

esp_websocket_client_handle_t ws = nullptr;
esp_transport_handle_t tls_transport = nullptr, websocket_transport = nullptr;
std::string ws_uri, headers, fragment;
std::string device_id;
uint64_t next_retry = 0, connecting_at = 0;
unsigned retries = 0;
std::atomic<uint32_t> serial{0};
std::atomic<bool> active{false};
std::atomic<State> visual_state{State::Idle};
std::atomic<uint32_t> upload_count{0}, reconnect_count{0};
std::atomic<uint32_t> received_audio_count{0};
std::atomic<uint32_t> captured_samples{0}, processed_samples{0},
    uploaded_samples{0};
std::atomic<float> processed_level{0};
uint32_t boot_id;
TaskHandle_t input_handle = nullptr, controls_handle = nullptr;
TaskHandle_t session_handle = nullptr, graphics_handle = nullptr, rgb_handle = nullptr;
#if PIKOO_DRIVER_JD9853
void signal_display() {
  if (graphics_handle)
    xTaskNotifyGive(graphics_handle);
}
void page_changed() {
  dim_at = esp_timer_get_time() / 1000 + board::lcd147::DimAfter;
  pressed_control = 0;
  signal_display();
}
bool wake_display(uint64_t at) {
  dim_at = at + board::lcd147::DimAfter;
  if (!reduced_light)
    return false;
  // The graphics task owns the physical PWM transition and its 600 ms gate.
  signal_display();
  return true;
}
bool fully_lit(uint64_t at) { return !reduced_light && at >= review_after; }
#endif
void signal_session() { if (session_handle) xTaskNotifyGive(session_handle); }
TaskHandle_t capture_handle = nullptr, process_handle = nullptr,
             playback_handle = nullptr, sender_handle = nullptr,
             backend_handle = nullptr;
#if PIKOO_HAS_AUDIO
const esp_afe_sr_iface_t *afe;
esp_afe_sr_data_t *afe_data;
#endif
[[maybe_unused]] void kick_playback() { if (playback_handle) xTaskNotifyGive(playback_handle); }
uint64_t now() { return esp_timer_get_time() / 1000; }
[[maybe_unused]] void signal_audio() {
  for (auto h : {capture_handle, process_handle}) if (h) xTaskNotifyGive(h);
}
[[maybe_unused]] void signal_workers() {
  for (auto h : {graphics_handle, rgb_handle, playback_handle, sender_handle, backend_handle})
    if (h) xTaskNotifyGive(h);
  signal_audio();
}
[[maybe_unused]] void park(TaskPulse &pulse, TickType_t wait = portMAX_DELAY) {
  pulse.park();
  ulTaskNotifyTake(pdTRUE, wait);
  pulse.beat(now());
}
void cancel_backend();
void rgb_failure() {
#if PIKOO_HAS_RGB
  board::rgb::notify(board::rgb::Feedback::Failure, now());
  if (rgb_handle) xTaskNotifyGive(rgb_handle);
#endif
}
void enqueue_backend(const std::string &, const std::string &, uint64_t);
bool enqueue_control(std::string json);
void play_local_audio(const std::string &b64);
void clear_audio(bool notify);
void start_listening() {
#if PIKOO_CAMERA_COMPANION
  if (voice_exit || stop_request || muted) return;
  narration = Narration::None;
  round_policy.listen(now());
#endif
  capture_active = network_ready() && audio_enabled && !muted && voice_connected && !overflow;
  if (!capture_active || !sync_capture() || !board::microphone_active() ||
      !capture_active || muted || !voice_connected || net_down || overflow || stop_request) {
    uploading = capture_active = false;
    history.finish(now(), muted ? "muted" : !network_ready() ? "wifi_lost" : "microphone_start");
    session.state = State::Offline;
    net_down = true;
    return;
  }
  const auto ready = now();
#if PIKOO_CAMERA_COMPANION
  if (voice_exit || stop_request || muted) {
    uploading = capture_active = false;
    sync_capture();
    return;
  }
  round_policy.listen(ready);
  opening.arm(call_generation.load(), ready);
  history.note(ready,"opening_armed",int(pikoo::camera_companion::Opening::DelayMs));
#endif
  history.phase(ready, "chat");
  uploading = true;
  signal_audio();
  session.state = State::Listening;
}
PIKOO_AGENT_BSS pikoo::LiveAgent
    agent(family, {enqueue_control,
                   [](unsigned rate) {
                     {
                       std::lock_guard<std::mutex> lock(play_mutex);
                       if (!playback.set_sample_rate(rate)) {
                         fail_queue(4);
                         return;
                       }
                     }
#if PIKOO_LIVE_VIDEO
                     if (rtc_enabled) {
                       release_peer_budget();
                       health.live_rx.beat(now());
                       ws_established=true;
                     }
#endif
                     history.note(now(), "live_started");
                     live_stream.ready("local", connection_epoch.load());
                     continuous_audio = true;
                     session.voice_ready(now());
                     voice_connected = true;
                     interaction.greeting_sent();
#if PIKOO_CAMERA_COMPANION
                     switch (round_policy.live_ready(now())) {
                     case RoundAction::Offline:
                       history.finish(now(), round_policy.connect_failure());
                       net_down = true;
                       break;
                     case RoundAction::PlayConnected:
                       session.state = State::Speaking;
                       history.phase(now(), "connected_cue");
                       request_prompt(RoundPrompt::Connected);
                       break;
                     case RoundAction::Listen:
#if PIKOO_LIBRARY
                       if (start_reader())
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
                                    code == 429 ? "rate_limit" : "live_protocol");
                     history.note(now(), "provider_code", code);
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
uint64_t search_token = 0; // Only Session records the active tool and its matching reply.
std::atomic<uint64_t> summary_token{0}, summary_scope{0};
std::optional<pikoo::HttpRequest> summary_pending;
std::optional<pikoo::HttpResult> summary_completed;
void cancel_summary();
std::atomic<size_t> playback_peak_samples{0};
std::atomic<size_t> upload_peak_frames{0};
PIKOO_AGENT_BSS pikoo::BackendAgent backend(
    family,
    [](pikoo::HttpRequest request) {
      if (request.purpose == pikoo::HttpPurpose::Search) {
        search_token = request.token;
        const auto at = now();
        history.note(at, "search_submit", int(request.deadline > at ? request.deadline-at : 0));
      }
      cancel_summary();
      backend_token = request.token;
      backend_scope = request.scope;
      std::lock_guard<std::mutex> lock(backend_mutex);
      backend_requests.clear();
      backend_requests.push_back(std::move(request));
      if (backend_handle) xTaskNotifyGive(backend_handle);
    },
    [](const std::string &id, const std::string &result) {
      // A task can hit its overall deadline before the worker reports HTTP.
      // Retire the pending token here so late replies cannot affect a later call.
      if (search_token) {
        history.note(now(), "search_cancel");
        search_token = 0;
      }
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
#undef PIKOO_AGENT_BSS
void gate_off();
void mute_capture() {
  [[maybe_unused]] const bool changed = !muted.exchange(true);
  gate_off();
#if PIKOO_HAS_RGB
  if (changed && !board::microphone_active()) {
    board::rgb::notify(board::rgb::Feedback::Mute, now());
    if (rgb_handle) xTaskNotifyGive(rgb_handle);
  }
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
// The following implementation units share this board's private state.
// Include them once here, not as independent translation units. Pure policy,
// diagnostics and liveness checks are also compiled by the host tests.
#include "network_budget.hpp"
#include "backend_worker.inc"
// Keep isolation until the session task invalidates all pre-expiry events.
bool local_wake_test() { return wake_test_until_ms.load() != 0; }
void post_wake(Wake wake) {
#if PIKOO_WIFI_SETUP
  if (wifi_setup) return;
#endif
  if (!muted && !local_wake_test() && wake.epoch == stream_epoch)
    { wakes.post(wake); signal_session(); }
}
// clang-format off
#include "live_transport.inc"
#include "audio_pipeline.inc"
#if PIKOO_HAS_SD
void check_media();
#endif
#include "round_lifecycle.inc"
#include "media_worker.inc"
#include "preview_controller.inc"
#include "library.inc"
// clang-format on
void publish_state() { visual_state = session.state; }
#include "visual_workers.inc"
#include "diagnostics.inc"
#include "hardware_plugins.inc"
#include "runtime_report.hpp"
#include "device_controls.inc"
#include "rtc_sender.inc"
#include "live_sender.inc"
#include "session_controller.inc"
#include "audio_startup.inc"
} // namespace
extern "C" void app_main() {
  // Small default allocations add up during the proxy and service TLS
  // handshakes. Prefer PSRAM above 32 bytes so the AES driver can still
  // allocate DMA buffers while the Flash worker owns its internal stack.
  heap_caps_malloc_extmem_enable(32);
  if (heap_caps_register_failed_alloc_callback(track_allocation_failure) != ESP_OK)
    ESP_LOGW("pikoo", "DMA allocation diagnostics unavailable");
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
#if PIKOO_DRIVER_JD9853
  board::lcd147::prepare_standby();
#endif
  power.begin();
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
  if (PIKOO_HAS_WAKE) {
    // The queue contains copied PCM, never DMA buffers. Leave internal
    // memory for the radio, I2S and TLS even when SQLite is mounted.
    static StaticQueue_t wake_queue_state;
    constexpr unsigned slots = PIKOO_CAMERA_COMPANION ? 8 : 4;
    auto *pcm = static_cast<uint8_t *>(heap_caps_malloc(
        slots * sizeof(LocalWakeAudio), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (pcm)
      wake_queue = xQueueCreateStatic(slots, sizeof(LocalWakeAudio), pcm,
                                     &wake_queue_state);
  }
  if (!upload_queue) health.fail(TaskHealth::UploadQueue);
  if (PIKOO_HAS_WAKE && !wake_queue) health.fail(TaskHealth::WakeQueue);
  boot_id = esp_random();
  history.note(now(), "boot", int(esp_reset_reason()));
#if PIKOO_CAMERA_COMPANION
  journal.start();
  history.note(now(), "boot_standby");
#endif
  family_ready = pikoo::start_memory(family);
  agent.memory_enabled = family_ready;
  agent.drain_progress = [](uint64_t at) { observe_playback(at, true); };
  agent_ready = pikoo::load_agent_config(agent_config);
#if PIKOO_HAS_WIFI
  pikoo::wifi::initialize(std::move(agent_config.networks), pikoo::save_wifi_profiles);
#endif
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
  camera_key_ready = button_ready && pikoo::hardware::CameraButton;
  library_key_ready = board::user_button_init(board::Key::Library) == ESP_OK;
  call_key_ready = board::user_button_init(board::Key::Call) == ESP_OK;
  button_ready = button_ready || library_key_ready || call_key_ready;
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
    // On video builds share a time slice with the transport between DMA
    // completions. Audio (6+) and emergency controls (9) still preempt it.
    constexpr int display_priority = PIKOO_LIVE_VIDEO ? 5 : (PIKOO_DRIVER_JD9853 ? 4 : 2);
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
#if PIKOO_DRIVER_JD9853 && CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM
    // Rendering never performs cache-disabled Flash operations. Only its
    // stack moves to PSRAM. Keep the TCB and the LCD DMA strip internal.
    const auto display_task = xTaskCreatePinnedToCoreWithCaps(
        graphics_task, "display", 8192, nullptr, display_priority, &graphics_handle, 1,
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
    const auto display_task = xTaskCreatePinnedToCore(
        graphics_task, "display", 8192, nullptr, display_priority, &graphics_handle, 1);
#endif
    if (display_task != pdPASS) {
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
    // Backend only performs HTTP and posts results. Flash
    // commits remain on internal stacks in the session and storage tasks.
#if PIKOO_LIVE_VIDEO
    // Let the scheduler use either core. LensLoad requires fresh idle
    // pulses on both before lending a request one priority level.
    constexpr auto http_priority=tskIDLE_PRIORITY;
    constexpr auto http_core=tskNO_AFFINITY;
#else
    constexpr auto http_priority=3;
    constexpr auto http_core=1;
#endif
#if PIKOO_CAMERA_COMPANION && CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM
    const auto backend_started = xTaskCreatePinnedToCoreWithCaps(
        backend_task, "backend", 12288, nullptr, http_priority, &backend_handle, http_core,
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
    const auto backend_started = xTaskCreatePinnedToCore(
        backend_task, "backend", 12288, nullptr, http_priority, &backend_handle, http_core);
#endif
    if (backend_started != pdPASS) {
      backend_handle = nullptr;
      health.fail(TaskHealth::Backend);
    }
  } else
    ESP_LOGW("pikoo", "USB service configuration required; local memory "
                      "available if storage is healthy");
#if PIKOO_HAS_SD
  read_file_consent();
  backend.media_generation = current_card;
  backend.submit_work = save_work;
  if (sd_enabled)
    ++sd_request;
  // Keep the TCB and SDMMC DMA internal. Mount-time NVS work is sent to
  // the Flash worker. Without that worker an internal SD stack is mandatory.
  BaseType_t sd_started = pdFAIL;
#if PIKOO_CAMERA_COMPANION && CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM
  if (family_ready)
    sd_started = xTaskCreatePinnedToCoreWithCaps(
        update_sd, "sd", 12288, nullptr, 2, &sd_worker, tskNO_AFFINITY,
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#endif
  if (sd_started != pdPASS &&
      xTaskCreate(update_sd, "sd", 12288, nullptr, 2, &sd_worker) != pdPASS) {
    sd_worker = nullptr;
    health.fail(TaskHealth::Sd);
    sd_error = ESP_ERR_NO_MEM;
    sd_completed = sd_request.load();
  }
#endif
  // Keep these stacks internal. Leave headroom for the less frequent tool
  // and maintenance paths as well as for normal voice and camera work.
  constexpr auto session_stack = PIKOO_CAMERA_COMPANION ? 12288 : 18432;
  session_started = xTaskCreatePinnedToCore(session_task, "session", session_stack,
                       nullptr, 5, &session_handle, 1) == pdPASS;
  if (!session_started) {
    health.fail(TaskHealth::Session);
    muted = true;
    gate_off();
    board::silence();
    session.mute();
    publish_state();
    history.note(now(), "session_init_failed");
  }
#if PIKOO_HAS_RGB
  rgb_ready = board::rgb::init() == ESP_OK;
  if (rgb_ready) {
#if PIKOO_CAMERA_COMPANION && CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM
    // Keep internal RAM for Live and audio. Only
    // the animation task's stack moves. RMT still reads the driver's grb buffer.
    rgb_ready = xTaskCreatePinnedToCoreWithCaps(
        rgb_task, "rgb", 3072, nullptr, 2, &rgb_handle, tskNO_AFFINITY,
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS;
#else
    rgb_ready = xTaskCreate(rgb_task, "rgb", 3072, nullptr, 2, &rgb_handle) == pdPASS;
#endif
  }
  if (!rgb_ready) health.fail(TaskHealth::Rgb);
#endif
#if PIKOO_HAS_BUTTON || PIKOO_HAS_TOUCH
  if (xTaskCreatePinnedToCore(input_task, "inputs", 5120, nullptr, 9, &input_handle, 0) != pdPASS) {
    health.fail(TaskHealth::Controls);
    button_ready = touch_ready = false;
  }
#endif
  if (xTaskCreatePinnedToCore(controls_task, "controls", 8192, nullptr, 9, &controls_handle,
                              0) != pdPASS) {
    // The application task already has 12 KiB. Keep USB diagnostic
    // access alive even when a separate controls stack cannot be allocated.
    health.fail(TaskHealth::Controls);
    controls_task(nullptr);
  }
}
