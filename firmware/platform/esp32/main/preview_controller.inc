// SPDX-License-Identifier: Apache-2.0
#if PIKOO_HAS_CAMERA
void reset_photo() {
  pikoo::camera::preview(false);
  set_preview(false);
  signal_display();
}
bool photo_screen_ready() {
  return module_seen && board::lcd147::transfer_healthy() && !screen_sleep &&
         camera_enabled && camera_worker && display_ready && display_enabled &&
         board::brightness() > 0;
}

void open_viewfinder(uint64_t at) {
  if (local_wake_test()) return;
  screen_sleep=false;
  camera_hint_until = camera_button_feedback_until = 0;
#if PIKOO_HAS_TOUCH
  // Only an explicit open can recover a lost touch link. A failed LCD
  // transfer, a missing boot-time panel or a dead worker stays isolated.
  if (!camera_active && !module_seen &&
      display_ready && display_enabled && board::lcd147::transfer_healthy() &&
      board::module_ack()) {
    touch_ready = true;
    module_seen = true;
    panel_health = Health::Ready;
    history.note(at, "touch_recovered");
  }
#endif
  if (!photo_screen_ready()) {
    history.note(at, "preview_unavailable");
    camera_button_feedback_until = at + 2200;
    return;
  }
  if (camera_active) return;
  board::lcd147::show_demo(board::lcd147::Screen::Status);
  preview_opened_at = at;
  preview_first_ms = 0;
#if PIKOO_MOMENTS
  pikoo::camera::retain_preview(files_allowed && current_card());
#endif
  set_preview(true);
  history.note(at, "camera_preview");
  signal_display();
}

#include "video_lens.inc"
void tick_preview(uint64_t at) {
  if (!camera_active) return;
  if (preview_opened_at && preview_ready(at)) {
    preview_first_ms = uint32_t(at - preview_opened_at);
    preview_opened_at = 0;
    history.note(at, "camera_first_ms", preview_first_ms);
  }
  auto last = preview_frame_at.load();
  if (!last) last = preview_opened_at;
  if (!photo_screen_ready() || !last ||
      at > last + (pikoo::camera::preview_retrying() ? 10000 : 6000)) {
    history.note(at,"preview_stalled");
    reset_photo();
  }
}
#endif
