// SPDX-License-Identifier: Apache-2.0
// Shared by the firmware coordinator and its deterministic host fixture.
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
  uint64_t shown = 0;
  uint32_t rendered = 0;
};
struct PhotoEvent {
  PhotoAction action;
  uint32_t revision;
};
bool review_ready(const PhotoDisplay &shot, uint64_t at) {
  return shot.stage == PhotoStage::Review && shot.photo && shot.image &&
         shot.rendered == shot.photo &&
         pikoo::camera_companion::confirmation_ready(shot.shown, at);
}
std::mutex photo_mutex;
PhotoDisplay photo_display;
std::deque<PhotoEvent> photo_events;
std::atomic<bool> camera_worker{false}, camera_preview{false};
std::atomic<uint32_t> photo_sends{0};
std::atomic<uint64_t> preview_frame_at{0};
uint64_t preview_opened_at = 0;
std::atomic<uint32_t> preview_first_ms{0};
std::atomic<uint32_t> preview_displayed{0}, preview_latency_ms{0};
std::atomic<uint32_t> preview_age_us{0};
std::atomic<int> photo_http_status{0};
std::atomic<uint64_t> photo_shutter{0};
std::atomic<uint32_t> photo_silence_frames{0};
std::string photo_question;
uint32_t photo_session = 1;
uint64_t question_since = 0, photo_confirmed_at = 0;
using pikoo::camera_companion::VisionStage;
pikoo::camera_companion::PhotoVoice photo_voice;
std::atomic<bool> camera_active{false};
// The TX worker may outlive a button gesture. Only a matching event can
// leave its queue. The speaker separately reports the first I2S write.
std::atomic<uint32_t> observation_allowed{0}, observation_played{0};
// Spoken delivery can finish before the last context ACK. Invalidate
// context chunks on image/connection changes, not playback completion.
std::atomic<uint32_t> selection_epoch{1};
bool observation_control = false;
bool ack_logged = false;
std::atomic<uint32_t> vision_cancels{0}, vision_stale{0}, vision_reuse{0},
    vision_connects{0}, vision_latency{0}, vision_first_voice{0},
    vision_deferred{0}, preview_fps_x10{0};
std::atomic<VisionStage> vision_stage{VisionStage::Idle};
std::atomic<uint8_t> vision_percent{0};
#ifdef ESP_PLATFORM
EXT_RAM_BSS_ATTR
#endif
std::optional<pikoo::VisionResult> photo_answer;
bool vision_radio = false; // session task owns both radio users
bool session_radio = false;
TaskHandle_t vision_handle = nullptr;
PhotoDisplay photo_snapshot() {
  std::lock_guard<std::mutex> lock(photo_mutex);
  return photo_display;
}
bool preview_ready(uint64_t at) {
  const auto frame = preview_frame_at.load();
  return camera_preview && frame && at >= frame && at - frame < 1000;
}
// Avoid competing with sensor register programming on the shared bus.
// The input task still samples physical keys, including K2 to close.
bool sensor_transition(uint64_t at) {
  std::lock_guard<std::mutex> lock(photo_mutex);
  return photo_display.stage == PhotoStage::Capture ||
         (photo_display.stage == PhotoStage::Preview && !preview_ready(at));
}
void publish_photo(std::shared_ptr<const pikoo::camera::Image> image = {},
                   const char *message = "", std::string answer = {}) {
  std::lock_guard<std::mutex> lock(photo_mutex);
  camera_preview = false;
  preview_frame_at = 0;
  photo_display = {photo_flow.stage(), photo_flow.photo(), std::move(image),
                   message, std::move(answer), photo_display.revision + 1,
                   0, 0};
  camera_active = photo_flow.stage() != PhotoStage::Idle;
  photo_events.clear();
#if PIKOO_DRIVER_JD9853
  page_changed();
#endif
}
void local_photo_action(PhotoAction action, uint32_t revision) {
  std::lock_guard<std::mutex> lock(photo_mutex);
  if (action != PhotoAction::None && revision == photo_display.revision &&
      photo_events.size() < 4)
    photo_events.push_back({action, revision});
}
bool speak_photo_on_ready();
void reset_photo();
std::atomic<uint64_t> vision_token{0}, vision_scope{0};
struct VisionRequest {
  pikoo::VisionResult result;
  std::shared_ptr<const pikoo::camera::Image> image;
  uint64_t confirmed_at, queued_at, deadline;
};
std::mutex vision_mutex;
#ifdef ESP_PLATFORM
EXT_RAM_BSS_ATTR
#endif
std::optional<VisionRequest> vision_pending;
#ifdef ESP_PLATFORM
EXT_RAM_BSS_ATTR
#endif
std::optional<pikoo::VisionResult> vision_completed;
std::atomic<bool> vision_busy{false};
