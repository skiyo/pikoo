// SPDX-License-Identifier: Apache-2.0
// Drive the shipping camera/voice controllers with fake time and peripherals.
// This test never opens an audio device, camera, serial port or network socket.
#include "camera_companion.hpp"
#include "parallel_vision.hpp"
#include "pikoo_resources.hpp"
#include "photo_flow.hpp"
#include "session_trace.hpp"
#include "task_health.hpp"
#include "ov5640.hpp"
#include "lcd147.hpp"
#include "pikoo_files.hpp"
#include "pikoo_policy.hpp"
#include "pikoo_vision.hpp"
#include "pikoo_core.hpp"
#include "pikoo_interaction.hpp"
#include <cassert>
#include <cstring>
#include <ctime>
#include <iostream>
#include <mutex>
#include <optional>
#include <utility>

#define PIKOO_CAMERA_COMPANION 1
#define PIKOO_HAS_CAMERA 1
#define PIKOO_LIBRARY 1
#define PIKOO_HAS_TOUCH 1
#define ESP_LOGI(...) ((void)0)
using TaskHandle_t = void *;
using namespace pikoo::camera_companion;
using RoundPhase = Phase;
using RoundPrompt = Prompt;
std::atomic<uint32_t> live_quiet_ms{0}, live_idle_blockers{0};
using pikoo::diagnostic::Wake;
using pikoo::diagnostic::Source;
using State = pikoo::Session::State;
namespace pikoo::camera {
Capture still;
bool retry_in_flight = false;
bool preview_retrying() { return retry_in_flight; }
void cancel() { still = {}; }
void snap(uint32_t id) {
  auto image = std::make_shared<Image>();
  image->bytes = 4;
  image->jpeg.reset(new uint8_t[4]{255, 216, 255, 217}, std::default_delete<uint8_t[]>());
  still = {id, image};
}
Capture take() { return std::exchange(still, {}); }
}
namespace board {
namespace lcd147 {
void show_demo(Screen) {}
bool transfer_healthy() { return true; }
bool screen_visible() { return true; }
}
bool present = true;
bool module_ack() { return present; }
void silence() {}
int brightness() { return 50; }
float speaker_level() { return 0; }
}

PanelRecovery panel_recovery;
#include "photo_state.inc"
#include "photo_touch.inc"
uint64_t clock_ms = 100, quiet_until = 0, next_retry = 0;
uint64_t local_audio_at = 0, narration_at = 0;
std::atomic<uint64_t> speech_at{0}, camera_button_feedback_until{0}, camera_hint_until{0};
uint32_t stream_epoch = 1, connection_epoch = 1, boot_id = 1;
unsigned closes = 0, uploads = 0, opens = 0;
bool muted = false, wifi_enabled = true, stop_request = false, voice_exit = false;
bool audio_ready = true, audio_enabled = true, agent_ready = true, camera_enabled = true;
bool voice_connected = false, net_down = false, overflow = false, keys_block_send = false;
bool screen_sleep = false, module_seen = true, display_enabled = true, display_ready = true;
bool greeting_control = false, local_interrupt_gate = false, round_network = false;
bool online = true, uploading = false;
bool wake_enabled = true, wake_ready = true;
std::mutex play_mutex;
pikoo::Playback playback;
pikoo::Session session;
pikoo::Interaction interaction;
pikoo::diagnostic::Trace history;
pikoo::diagnostic::Inbox wakes;
Policy round_policy;
pikoo::AgentConfig agent_config;
bool has_networks() { return !agent_config.networks.empty(); }
enum class Narration { Reading, None, WaitingPhoto, Photo, Greeting, Farewell };
Narration narration = Narration::None;
struct { bool running = false; bool busy() { return running; } } backend;
struct { void fault(uint32_t, int, pikoo::diagnostic::Summary) {} } journal;
int esp_reset_reason() { return 0; }
enum class Health { Ready, Missing };
Health panel_health = Health::Ready;
bool local_wake_test() { return false; }
void rgb_failure() {}
void cancel_summary() {}
uint64_t now() { return clock_ms; }
bool network_ready() { return round_network && online; }
void sync_capture() {}
void xTaskNotifyGive(TaskHandle_t h) { assert(h); ++uploads; }
bool prompt_pending() { return false; }
void request_prompt(Prompt) {}
std::vector<std::string> sent;
pikoo::FamilyStore store([](const auto &) { return true; });
pikoo::LiveAgent agent(store, {[](const std::string &event) {
  sent.push_back(event);
  return true;
}, [](unsigned) {}, [](const std::string &) {}, [](int) { assert(false); }});
int close_code = 0;
void gate_off() { uploading = false; }
void end_socket() {
  if (voice_connected) ++closes;
  ++connection_epoch;
  voice_connected = uploading = false;
  narration = Narration::None;
  local_audio_at = 0;
  agent.reset();
}
void start_listening() {
  assert(voice_connected);
  uploading = true;
  narration = Narration::None;
  round_policy.listen(now());
}
std::atomic<bool> shelf_open{false}, album_open{false}, shelf_request{false},
    shelf_exit{false};
bool touch_ready = true, sd_enabled = true, files_allowed = true, lit = true;
unsigned card = 5;
unsigned current_card() { return card; }
void signal_session() {}
void page_changed() {}
void check_media() {}
bool fully_lit(uint64_t) { return lit; }
void set_file_consent(bool allow) { files_allowed = allow; }
void close_library();
#include "media_job.inc"
std::optional<MediaJob> file_task;
bool queue_file(MediaJob job) {
  assert(!file_task);
  file_task = std::move(job);
  return true;
}
using board::lcd147::Mark;
struct Record {
  pikoo::Episode entry;
  Mark disk = Mark::None;
} current_record;
Mark photo_disk;
struct Pending {
  std::shared_ptr<const pikoo::Episode> entry;
  unsigned card;
  Mark disk;
  uint64_t policy;
};
std::deque<Pending> pending_records;
void begin_record(uint32_t) { current_record = {}; }
auto &family = store;
#include "round_lifecycle.inc"
#include "photo_controller.inc"
#include "library.inc"
unsigned manual_cancels = 0;
void cancel_backend() { ++manual_cancels; }
#include "conversation_controls.inc"

void ready() {
  ++opens;
  voice_connected = true;
  agent.start(now(), false, 16000, true);
  agent.receive(R"({"type":"session.started"})", now());
}
void cold_ready() {
  assert(round_policy.phase() == Phase::Connecting);
  assert(round_policy.live_ready(++clock_ms) == Action::Listen);
  ready();
  assert(speak_photo_on_ready());
  assert(!uploading && narration == Narration::WaitingPhoto);
}
void compose() {
  if (photo_flow.stage() == PhotoStage::Idle) open_viewfinder(++clock_ms);
  assert(photo_flow.stage() == PhotoStage::Preview);
  for (int i = 0; i < 1800; ++i) {
    clock_ms += 1000;
    camera_preview = true;
    preview_frame_at = clock_ms;
    tick_photo(clock_ms, false);
  }
  take_photo(++clock_ms);
  tick_photo(++clock_ms, false);
  assert(photo_flow.stage() == PhotoStage::Review);
  photo_display.shown = clock_ms;
  photo_display.rendered = photo_display.photo;
  auto before = uploads;
  send_photo(photo_display.revision, clock_ms + 599);
  assert(uploads == before && photo_flow.stage() == PhotoStage::Review);
  clock_ms += 1800000;
  tick_photo(clock_ms, false);
  assert(photo_flow.stage() == PhotoStage::Review);
}
void confirm_checkmark() {
  using board::lcd147::Gesture;
  using board::lcd147::Point;
  const unsigned before = uploads;
  const auto shot = photo_snapshot();
  assert(review_ready(shot, clock_ms));
  Gesture g;
  const Point check{274, 56}, picture{92, 64};
  auto touch = [&](bool down, Point p, const PhotoDisplay &frame, uint64_t at) {
    return photo_touch(g, frame, 90, down, p, at);
  };
  auto ignored = [&](bool down, Point p, const PhotoDisplay &frame, uint64_t at) {
    assert(touch(down, p, frame, at) == PhotoAction::None);
  };
  ignored(false, {}, shot, shot.shown);
  // A finger already down before the 600 ms gate cannot confirm on release.
  ignored(true, check, shot, shot.shown + 599);
  ignored(true, check, shot, shot.shown + 601);
  ignored(false, {}, shot, clock_ms);
  ignored(true, picture, shot, clock_ms);
  ignored(true, check, shot, clock_ms);
  ignored(false, {}, shot, clock_ms);
  ignored(true, check, shot, clock_ms);
  ignored(true, picture, shot, clock_ms);
  ignored(true, check, shot, clock_ms);
  ignored(false, {}, shot, clock_ms);
  ignored(true, check, shot, clock_ms);
  g.cancel(); // overlapping key, dim wake, I2C failure or multi-touch
  ignored(true, check, shot, clock_ms);
  ignored(false, {}, shot, clock_ms);
  auto stale = shot;
  ++stale.revision;
  ignored(true, check, stale, clock_ms);
  ignored(false, {}, shot, clock_ms);
  stale = shot;
  stale.rendered = 0;
  ignored(true, check, stale, clock_ms);
  ignored(false, {}, shot, clock_ms);
  assert(uploads == before && photo_events.empty());
  ignored(true, check, shot, ++clock_ms);
  const auto event = touch(false, {}, shot, ++clock_ms);
  assert(event == PhotoAction::Send);
  ignored(false, {}, shot, ++clock_ms);
  local_photo_action(event, shot.revision);
  // A duplicate action (e.g. simultaneous K3) must not send twice.
  local_photo_action(PhotoAction::Send, shot.revision);
  tick_photo(++clock_ms, false);
  tick_photo(++clock_ms, false);
  assert(round_network && vision_pending && uploads == before + 1);
  assert(photo_flow.stage() == PhotoStage::Sending);
}

void confirm() {
  auto before = uploads;
  send_photo(photo_display.revision, ++clock_ms);
  assert(round_network);
  tick_photo(++clock_ms, false);
  if (online) assert(uploads == before + 1 && vision_pending);
}
void finish(int status = 200) {
  assert(vision_pending);
  auto response = vision_pending->result;
  vision_pending.reset();
  response.http_status = status;
  if (status == 200) response.observation = "A leaf.";
  vision_completed = response;
  tick_photo(++clock_ms, false);
}
void offer_and_play(bool cold, bool lose_panel = false) {
  const auto n = sent.size();
  tick_photo_voice(++clock_ms, false);
  tick_photo_voice(++clock_ms, false);
  assert(sent.size() == n+1);
  auto message = pikoo::parse(sent.back());
  assert(pikoo::text(message.get(), "type") == "session.commentary.append");
  auto tag = pikoo::text(message.get(), "event_id");
  assert(!photo_voice.observe(clock_ms, connection_epoch, agent.observation_accepted()));
  agent.receive(R"({"type":"session.commentary.appended","client_event_id":")" +
                tag + "\"}", ++clock_ms);
  assert(agent.observation_accepted() && uploading != cold);
  assert(!photo_voice.observe(clock_ms, connection_epoch + 1, true));
  local_audio_at = ++clock_ms;
  tick_photo_voice(clock_ms, false);
  assert(vision_first_voice == 0 && !photo_voice.first_voice);
  // Exercise the real PCM queue and generation tags with a synthetic block.
  // The simulated speaker acknowledges its write but has not drained yet.
  int16_t samples[160] = {350};
  assert(playback.append("stream", samples, 160, photo_answer->request_id));
  pikoo::Playback::Chunk chunk;
  assert(playback.take(chunk) && chunk.observation == photo_answer->request_id);
  observation_played = chunk.observation;
  tick_photo_voice(clock_ms, true);
  assert(vision_first_voice != 0 && photo_voice.first_voice);
  if (lose_panel) {
    const auto before = uploads;
    display_ready = false;
    clock_ms += 24;
    tick_photo(clock_ms, false);
    assert(photo_answer && voice_connected && photo_voice.submitted);
    assert(uploading != cold && uploads == before);
  }
  if (cold) {
    // A complete answer can still be in the speaker at the old 15s cutoff.
    clock_ms = photo_voice.submitted + 15005;
    local_audio_at = clock_ms;
    tick_photo_voice(clock_ms, true);
    assert(voice_connected && !uploading && photo_voice.first_voice);
    assert(round_policy.phase() == Phase::Preparing && sent.size() == n + 1);
  }
  clock_ms += 900;
  tick_photo_voice(clock_ms, true);
  assert(uploading != cold);
  playback.drained(chunk);
  tick_photo_voice(++clock_ms, false);
  assert(uploading && !photo_voice.submitted && round_policy.phase() == Phase::Chat);
  assert(photo_flow.stage() == PhotoStage::Answer && photo_display.image &&
         !photo_display.image->jpeg);
}

// Use real page revision gates, gestures delivered at release and a fake
// card queue. Opening an archived JPEG never sends a vision request.
void album_test() {
  board::present = true;
  display_ready = true;
  const auto initial = uploads;
  auto press = [](char key) {
    shelf_rendered(shelf_revision, true);
    clock_ms += 601;
    shelf_post(shelf_revision, key);
    library_tick(clock_ms);
  };
  auto finish_card = [](MediaJob::Kind expected) {
    assert(file_task && file_task->kind == expected);
    MediaJob result = std::move(*file_task);
    file_task.reset();
    result.ok = true;
    auto frame = std::make_shared<pikoo::camera::Image>();
    frame->jpeg = std::make_shared<uint8_t>(42);
    if (expected == MediaJob::Album) {
      result.count = 2;
      for (unsigned i = 0; i < 2; ++i) {
        pikoo::FileEntry file;
        file.id = i + 1;
        file.kind = pikoo::FileKind::Photo;
        file.seal = std::string(64, 'a' + i);
        result.entries.push_back(file);
        result.tiles[i] = frame;
      }
    } else if (expected == MediaJob::Open)
      result.image = frame;
    library_result(result);
  };
  auto open = []() {
    open_viewfinder(++clock_ms);
    local_photo_action(PhotoAction::Library, photo_display.revision);
    tick_photo(++clock_ms, false);
    library_tick(clock_ms);
    assert(album_open && !camera_active);
  };
  open();
  finish_card(MediaJob::Album);
  assert(!round_network && library.page == Page::Grid);
  auto draft = std::make_shared<pikoo::Episode>();
  draft->summary = "黄色花瓣";
  draft->file_seal = std::string(64, 'a');
  draft->file_id = 1;
  pending_records.push_back({draft, card, Mark::Good, family.photo_policy()});
  press('1');
  finish_card(MediaJob::Open);
  assert(library.selected.id == 1 && !voice_connected);
  assert(library.draft == draft && library.selected_memory.id.empty());
  pending_records.front().card = card + 1;
  assert(!selected_draft());
  pending_records.front().card = card;
  pending_records.front().disk = Mark::Busy;
  assert(!selected_draft());
  pending_records.front().disk = Mark::Good;
  ++clock_ms;
  conversation_press(clock_ms, {Source::K1, stream_epoch, clock_ms});
  ready();
  start_listening();
  auto epoch = connection_epoch;
  press(0);
  assert(library.injected == epoch && uploading);
  const auto token = selection_epoch.load();
  press('>');
  assert(selection_epoch != token);
  finish_card(MediaJob::Open);
  press(0);
  assert(library.selected.id == 2 && library.injected == epoch && uploading);
  assert(!library.draft);
  pending_records.clear();
  ++clock_ms;
  conversation_press(clock_ms, {Source::K1, stream_epoch, clock_ms});
  assert(!voice_connected && !round_network && album_open &&
         library.page == Page::Picture);
  press('i');
  assert(!shelf_open && photo_flow.stage() == PhotoStage::Review &&
         photo_display.image && current_record.entry.file_id == 2 &&
         !round_network && uploads == initial);
  reset_photo();
  open();
  finish_card(MediaJob::Album);
  press('2');
  finish_card(MediaJob::Open);
  auto newer = std::make_shared<pikoo::Episode>(*draft);
  newer->file_id = 2;
  newer->file_seal = std::string(64, 'b');
  pending_records.push_back({newer, card, Mark::Good, family.photo_policy()});
  press('d');
  assert(library.page == Page::Picture && library.draft == newer);
  pending_records.clear();
  press('d');
  assert(library.page == Page::Picture && !library.draft && !file_task);
  press('d');
  auto stale = library.serial;
  press('d');
  assert(library.page == Page::Verify && !file_task);
  shelf_rendered(shelf_revision, true);
  shelf_post(library.serial, 'k'); // too soon
  clock_ms += 601;
  shelf_post(stale, 'k'); // page changed
  lit = false;
  shelf_post(library.serial, 'k');
  lit = true;
  library_tick(clock_ms);
  assert(!file_task);
  press('k');
  assert(file_task && file_task->file.id == 2 && file_task->removal == 'd');
  shelf_exit = true;
  library_tick(++clock_ms);
  finish_card(MediaJob::Delete);
  assert(!shelf_open && !round_network && uploads == initial);
  open();
  finish_card(MediaJob::Album);
  press('1');
  finish_card(MediaJob::Open);
  press('d');
  press('d');
  ++card;
  press('k');
  assert(!file_task && !album_open);
  std::cout << "PASS: signed album, selection changes, Live continuity and K3 "
               "delete barriers\n";
}
int main() {
  PhotoVoice timing;
  timing.confirm(true);
  timing.offer(100, 7);
  assert(!timing.timed_out(15099) && timing.timed_out(15100));
  assert(!timing.observe(1000, 8, true) && !timing.observe(1200, 7, false));
  assert(timing.observe(2312, 7, true));
  assert(!timing.observe(15099, 7, true));
  assert(!timing.timed_out(15105) && !timing.timed_out(32311));
  assert(timing.timed_out(32312) && !timing.drained(7, false));
  assert(!timing.drained(8, true) && timing.drained(7, true));
  timing.hangup();
  assert(!timing.timed_out(90000) && !timing.drained(7, true));

  vision_handle = &uploads;
  camera_worker = true;
  agent_config.networks.push_back({"synthetic", ""});
  agent_config.live.url = "wss://fixture.invalid";
  agent_config.llm = {"openai_responses", "https://fixture.invalid", "", "fixture"};
  agent.configure(agent_config);
  for (int i = 0; i < 500; ++i) {
    open_viewfinder(++clock_ms);
    camera_preview = true;
    preview_frame_at = ++clock_ms;
    take_photo(++clock_ms);
    tick_photo(++clock_ms, false);
    assert(photo_flow.stage() == PhotoStage::Review && photo_display.image);
    std::weak_ptr<const void> image(photo_display.image);
    reset_photo();
    assert(photo_flow.stage() == PhotoStage::Idle && image.expired());
    assert(!uploads && !round_network);
  }
  // No shutter, upload or fallback page while a stalled camera is recovering.
  open_viewfinder(++clock_ms);
  camera_preview = true;
  preview_frame_at = ++clock_ms;
  tick_photo(clock_ms, false);
  pikoo::camera::retry_in_flight = true;
  clock_ms += 6001;
  tick_photo(clock_ms, false);
  take_photo(clock_ms);
  assert(photo_flow.stage() == PhotoStage::Preview && !uploads && !shelf_request);
  pikoo::camera::retry_in_flight = false;
  preview_frame_at = ++clock_ms;
  tick_photo(clock_ms, false);
  assert(photo_flow.stage() == PhotoStage::Preview);
  reset_photo();
  for (bool live_first : {false, true}) {
    round_standby();
    compose();
    assert(!round_network && !uploading && !voice_connected);
    assert(!photo_voice.defers_idle(false, false)); // untimed review
    if (live_first) confirm();
    else confirm_checkmark();
    assert(photo_voice.defers_idle(true, false));
    if (live_first) cold_ready();
    finish();
    assert(photo_voice.defers_idle(false, true));
    if (!live_first) cold_ready();
    offer_and_play(true, live_first);
    if (live_first) {
      // Keep the idle boundary relative to the exact drain timestamp.
      tick_photo(clock_ms, false);
      assert(voice_connected && uploading && photo_answer);
      display_ready = true;
    }
    assert(!photo_voice.defers_idle(false, true)); // result page stays open
    reset_photo();
    assert(round_network && uploading);
    assert(!round_policy.idle_due(clock_ms + 19999, 0, false, false, false));
    assert(round_policy.idle_due(clock_ms + 20000, 0, false, false, false));
  }

  auto before = closes;
  agent.receive(R"({"type":"session.input_transcript.delta","event_id":"question","delta":"这是什么树？"})", ++clock_ms);
  agent.receive(R"({"type":"decision.event","source_event_id":"question","source_event_type":"session.input_transcript.delta","event":{"type":"decision.completed","decision":{"answers":[{"name":"interaction","choice":"addressed"}]}}})", ++clock_ms);
  for (int i = 0; i < 100; ++i) {
    compose();
    assert(uploading && voice_connected);
    if (!i) {
      assert(agent.recent_visual_question(clock_ms).empty());
      agent.receive(R"({"type":"session.input_transcript.delta","event_id":"other","delta":"秋天的树叶为什么会变黄？"})", ++clock_ms);
      agent.receive(R"({"type":"decision.event","source_event_id":"other","source_event_type":"session.input_transcript.delta","event":{"type":"decision.completed","decision":{"answers":[{"name":"interaction","choice":"addressed"}]}}})", ++clock_ms);
      tick_photo(++clock_ms, false);
      clock_ms += 2500;
    }
    confirm_checkmark();
    assert(vision_pending->result.question == (!i ? "这是什么树？" : ""));
    assert(uploading && voice_connected && round_policy.phase() == Phase::Chat);
    finish();
    auto n = sent.size();
    tick_photo_voice(++clock_ms, true);
    backend.running = true;
    tick_photo_voice(++clock_ms, false);
    backend.running = false;
    speech_at = clock_ms;
    tick_photo_voice(++clock_ms, false);
    assert(sent.size() == n && uploading);
    clock_ms += 800;
    offer_and_play(false);
    // Tap the result-page camera while Live is still connected. Reopening
    // must drop the still and invalidate any late gestures from that page.
    const auto answer = photo_snapshot();
    const auto sent_before = uploads;
    const auto session = photo_session;
    board::lcd147::Gesture g;
    auto tap = [&](bool down) {
      return photo_touch(g, answer, 90, down, {274, 136}, ++clock_ms);
    };
    assert(tap(false) == PhotoAction::None && tap(true) == PhotoAction::None);
    const auto again = tap(false);
    assert(again == PhotoAction::Open);
    local_photo_action(again, answer.revision);
    tick_photo(++clock_ms, false);
    assert(photo_session != session && photo_flow.stage() == PhotoStage::Preview);
    assert(!photo_display.image && !photo_answer && !preview_ready(clock_ms));
    assert(sensor_transition(clock_ms) && !vision_pending);
    local_photo_action(PhotoAction::Send, answer.revision);
    take_photo(++clock_ms); // no fresh frame yet
    tick_photo(++clock_ms, false);
    assert(photo_flow.stage() == PhotoStage::Preview && uploads == sent_before);
    assert(closes == before && voice_connected && uploading);
    if (i == 99) reset_photo();
  }
  assert(vision_reuse == 100 && opens == 2);
  for (int i = 0; i < 100; ++i) {
    compose();
    confirm();
    auto stale = vision_pending->result;
    stale.observation = "Never say this";
    local_photo_action(PhotoAction::StopSending, photo_display.revision);
    tick_photo(++clock_ms, false);
    assert(photo_flow.stage() == PhotoStage::Review && uploading);
    local_photo_action(PhotoAction::Retake, photo_display.revision);
    tick_photo(++clock_ms, false);
    assert(photo_flow.stage() == PhotoStage::Preview && uploading);
    camera_preview = true;
    preview_frame_at = ++clock_ms;
    take_photo(++clock_ms);
    tick_photo(++clock_ms, false);
    assert(photo_flow.stage() == PhotoStage::Review && photo_display.photo != stale.photo_id);
    photo_display.shown = clock_ms;
    photo_display.rendered = photo_display.photo;
    clock_ms += 601;
    confirm();
    vision_completed = stale;
    tick_photo(++clock_ms, false);
    assert(!photo_answer && photo_flow.stage() == PhotoStage::Sending);
    reset_photo();
  }
  assert(vision_stale == 100);
  compose();
  confirm();
  const auto prior_cancels = manual_cancels;
  manual_hangup(clock_ms);
  assert(manual_cancels == prior_cancels + 1);
  assert(vision_radio && round_network && !uploading);
  finish();
  tick_photo_voice(++clock_ms, false);
  assert(photo_answer && !voice_connected && !round_network && !uploading);
  assert(!photo_voice.offered && photo_voice.blocked);
  const auto messages = sent.size();
  clock_ms += 1800000;
  tick_photo(clock_ms, false);
  tick_photo_voice(clock_ms, false);
  assert(photo_answer && !voice_connected && !round_network && sent.size() == messages);
  conversation_press(clock_ms, {Source::K1, stream_epoch, clock_ms});
  ready();
  start_listening();
  offer_and_play(false);
  reset_photo();
  round_standby();
  compose();
  confirm();
  cold_ready();
  finish(429);
  assert(!uploading && !voice_connected && photo_display.image);
  assert(photo_flow.stage() == PhotoStage::Review);
  reset_photo();

  // An analysis error only releases its own cold connection. A fresh
  // confirmation retries the same JPEG without an implicit resubmission.
  compose();
  confirm();
  cold_ready();
  finish(401);
  assert(!photo_voice.blocked && !voice_connected);
  photo_display.shown = clock_ms;
  photo_display.rendered = photo_display.photo;
  clock_ms += 601;
  confirm();
  cold_ready();
  finish();
  tick_photo_voice(++clock_ms, false);
  assert(!uploading);
  clock_ms += 15001;
  tick_photo_voice(clock_ms, false);
  assert(!uploading && !voice_connected && photo_answer);
  assert(std::string(history.latest().reason) == "vision_ack_timeout");
  // The result on screen can support a deliberate new call. No new JPEG,
  // no unsolicited repetition, no stale context after a retake.
  const auto already_uploaded = uploads;
  ++clock_ms;
  conversation_press(clock_ms, {Source::K1, stream_epoch, clock_ms});
  ready();
  start_listening();
  const auto before_context = sent.size();
  tick_photo_voice(++clock_ms, false);
  tick_photo_voice(++clock_ms, false);
  assert(sent.size() == before_context + 1 && uploads == already_uploaded);
  assert(sent.back().find("session.thinking.append") != std::string::npos);
  assert(sent.back().find("A leaf.") != std::string::npos);
  assert(!photo_voice.submitted && uploading);
  reset_photo();
  assert(!photo_answer && !photo_voice.restore_context);
  round_standby();

  // A receipt is not speech. First speech is not proof the queue drained.
  for (bool audible : {false, true}) {
    compose();
    confirm();
    cold_ready();
    finish();
    tick_photo_voice(++clock_ms, false);
    auto offer = pikoo::parse(sent.back());
    const auto tag = pikoo::text(offer.get(), "event_id");
    agent.receive(R"({"type":"session.commentary.appended","client_event_id":")" +
                  tag + "\"}", ++clock_ms);
    if (audible) {
      observation_played = photo_answer->request_id;
      local_audio_at = clock_ms;
    }
    tick_photo_voice(clock_ms, audible);
    assert(photo_voice.first_voice == (audible ? clock_ms : 0));
    clock_ms = audible ? photo_voice.first_voice + PhotoVoice::PlaybackMs
                       : photo_voice.submitted + PhotoVoice::FirstVoiceMs;
    if (audible) local_audio_at = clock_ms;
    tick_photo_voice(clock_ms, audible);
    assert(!voice_connected && !uploading && !round_network && photo_answer);
    assert(std::string(history.latest().reason) ==
           (audible ? "vision_drain_timeout" : "vision_audio_timeout"));
    // Close the page during the new handshake. No text goes to this call.
    ++clock_ms;
    conversation_press(clock_ms, {Source::USB, stream_epoch, clock_ms});
    assert(photo_voice.restore_context);
    reset_photo();
    ready();
    start_listening();
    const auto count = sent.size();
    tick_photo_voice(++clock_ms, false);
    assert(!photo_voice.restore_context && sent.size() == count && uploading);
    round_standby();
  }

  // Interrupted delivery with no audio or ACK must not strand preconnection.
  compose();
  confirm();
  cold_ready();
  finish();
  tick_photo_voice(++clock_ms, false);
  assert(photo_voice.submitted && !uploading);
  observation_allowed = 0;
  photo_voice.submitted = 0;
  tick_photo_voice(++clock_ms, false);
  assert(!voice_connected && !uploading && !round_network && photo_answer);
  reset_photo();

  // A dropped Live session is not a lost Wi-Fi link.
  compose();
  confirm();
  cold_ready();
  round_offline(++clock_ms);
  assert(network_ready() && !voice_connected);
  finish();
  assert(photo_answer && !round_network && !uploading);
  reset_photo();
  round_standby();

  // A genuine panel fault must revoke the pending send, preserve the RAM
  // photo for review, and invalidate all old touches and late replies.
  compose();
  const auto reviewed = photo_snapshot();
  confirm_checkmark();
  const auto attempts = uploads;
  auto stale_reply = vision_pending->result;
  assert(panel_recovery.request());
  display_ready = false;
  tick_photo(++clock_ms, false);
  assert(photo_flow.stage() == PhotoStage::Review && !vision_token && !vision_pending);
  assert(photo_display.image == reviewed.image && !photo_display.rendered);
  assert(panel_recovery.start());
  panel_recovery.finish(true);
  publish_photo(photo_display.image);
  panel_recovery.state = PanelRecovery::Running;
  display_ready = true;
  stale_reply.observation = "Old image.";
  vision_completed = stale_reply;
  local_photo_action(PhotoAction::Send, reviewed.revision);
  tick_photo(++clock_ms, false);
  assert(!photo_answer && uploads == attempts && !round_network);
  photo_display.shown = clock_ms;
  photo_display.rendered = photo_display.photo;
  send_photo(photo_display.revision, clock_ms + 599);
  assert(photo_flow.stage() == PhotoStage::Review && uploads == attempts);
  clock_ms += 601;
  confirm();
  assert(uploads == attempts + 1);
  finish(429);
  reset_photo();
  round_standby();

  // K1 starts voice without closing review. An unrelated confirmed vision
  // failure cannot close a session that the user started.
  compose();
  ++clock_ms;
  conversation_press(clock_ms, {Source::K1, stream_epoch, clock_ms});
  assert(photo_flow.stage() == PhotoStage::Review && photo_display.image);
  ready();
  start_listening();
  confirm();
  finish(429);
  assert(uploading && voice_connected && photo_display.image);
  reset_photo();
  round_standby();

  online = false;
  compose();
  confirm();
  clock_ms += 20000;
  tick_photo(clock_ms, false);
  assert(photo_display.image && !round_network && !voice_connected);
  online = true;
  board::present = false;
  photo_display.shown = clock_ms;
  photo_display.rendered = photo_display.photo;
  clock_ms += 601;
  auto count = uploads;
  send_photo(photo_display.revision, clock_ms);
  assert(count == uploads && !round_network);
  assert(display_ready && photo_flow.stage() == PhotoStage::Review);

  // Lost touch ACK during a retake must never strand a healthy SPI panel.
  reset_photo();
  module_seen = touch_ready = false;
  panel_health = Health::Missing;
  open_viewfinder(++clock_ms);
  assert(photo_flow.stage() == PhotoStage::Idle && !module_seen);
  board::present = true;
  display_ready = false;
  open_viewfinder(++clock_ms);
  assert(!module_seen && !display_ready);
  display_ready = true;
  open_viewfinder(++clock_ms);
  assert(module_seen && touch_ready && panel_health == Health::Ready);
  assert(sensor_transition(clock_ms));
  camera_preview = true;
  preview_frame_at = clock_ms;
  assert(!sensor_transition(clock_ms));
  take_photo(++clock_ms);
  assert(sensor_transition(clock_ms));
  tick_photo(++clock_ms, false);
  assert(!sensor_transition(clock_ms) && photo_flow.stage() == PhotoStage::Review);
  open_viewfinder(++clock_ms);
  assert(sensor_transition(clock_ms) && count == uploads && !round_network);

  // Use the real farewell control and Live message with fake audio and time.
  reset_photo();
  round_standby();
  agent_config.language = "zh-CN";
  agent.configure(agent_config);
  for (int scenario = 0; scenario < 3; ++scenario) {
    wake_enabled = scenario != 1;
    wake_ready = scenario != 2;
    ++clock_ms;
    conversation_press(clock_ms, {Source::K1, stream_epoch, clock_ms});
    ready();
    start_listening();
    clock_ms += 20000;
    assert(round_policy.idle_due(clock_ms, 0, false, false, false));
    auto count_before = sent.size();
    round_retire(clock_ms);
    assert(!uploading && voice_connected && narration == Narration::Farewell);
    assert(sent.size() == count_before + 1);
    auto event = pikoo::parse(sent.back());
    assert(pikoo::text(event.get(), "type") == "session.commentary.append");
    auto content = pikoo::text(event.get(), "content");
    assert(content.find("goodbye") != std::string::npos);
    assert(content.find("zh-CN") != std::string::npos);
    assert((content.find("Hi, Pikoo") != std::string::npos) == (scenario == 0));
    ConnectionState connection{};
    connection.live_ready = true;
    if (scenario == 0) {
      local_audio_at = clock_ms + 4000;
      assert(!narration_drained(clock_ms + 4899));
      clock_ms += 4900;
      connection.speech_drained = narration_drained(clock_ms);
      assert(connection.speech_drained);
    } else if (scenario == 1) {
      assert(content.find("长按第一个按钮") != std::string::npos);
      ++clock_ms;
      conversation_press(clock_ms, {Source::K1, stream_epoch, clock_ms});
      assert(!uploading && round_policy.phase() == Phase::Standby);
      continue;
    } else {
      // No reply from the service must not keep a silent session billable.
      assert(round_policy.tick(clock_ms + 9999, connection) == Action::None);
      clock_ms += 10000;
    }
    assert(round_policy.tick(clock_ms, connection) == Action::Standby);
    assert(sent.size() == count_before + 1);
    round_standby();
    assert(!uploading && !round_network && quiet_until == clock_ms + 500);
  }

  album_test();
  // An Audio Board with the card mounted had plenty of external RAM but
  // insufficient internal memory for either request after starting Wi-Fi.
  auto admit = [](pikoo::ResourceSnapshot snapshot, bool live_pending) {
    pikoo::ResourceGovernor budget;
    return budget.acquire(pikoo::ResourceGovernor::Vision, snapshot, live_pending);
  };
  pikoo::ResourceSnapshot r{18027, 8704, 32000, 8192, 7500816, 900, 0, 80, 2, true};
  assert(!admit(r, true) && !admit(r, false));
  for (auto free : {48063u, 48831u}) {
    r.internal_free = free;
    r.internal_largest = 31744;
    assert(!admit(r, true) && admit(r, false));
    r.internal_free += 3072;
    assert(admit(r, true));
  }
  r = {48*1024, 12*1024, 16*1024, 4096, 768*1024, 900, 0, 80, 2, true};
  assert(admit(r, true));
  --r.internal_largest;
  assert(!admit(r, true) && admit(r, false));
  ++r.internal_largest;
  for (auto depth : {0u, 19u, 20u, 25u, 40u}) {
    r.microphone_queue_depth = depth;
    assert(admit(r, true) == (depth < 20) && admit(r, false) == (depth < 20));
  }
  r.microphone_queue_depth = 0;
  --r.dma_largest;
  assert(!admit(r, false));
  ++r.dma_largest;
  r.audio_buffer_ms = 249;
  assert(!admit(r, false));
  r.audio_buffer_ms = 900;
  r.session_delay_ms = 21;
  assert(!admit(r, false));
  std::cout << "PASS: 500 frame releases, simulated 30-minute preview/review, both cold-start orders, "
               "100 live shots and tap-to-preview returns, 100 stale replies, hangup, failure, consent, pressure and idle farewell\n";
}
