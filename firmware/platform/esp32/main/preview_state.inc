// SPDX-License-Identifier: Apache-2.0
// Session publishes immutable preview generations to the display task.
// The album and any decoded JPEG have no route to the video sender.
struct PreviewState {
  bool active = false;
  uint32_t revision = 0;
};
std::mutex photo_mutex;
PreviewState photo_display;
std::atomic<bool> camera_active{false}, camera_worker{false}, camera_preview{false};
std::atomic<uint32_t> preview_fps_x10{0}, preview_width{0}, preview_height{0};
std::atomic<uint64_t> preview_frame_at{0};
uint64_t preview_opened_at = 0;
std::atomic<uint32_t> preview_first_ms{0};
std::atomic<uint32_t> preview_displayed{0}, preview_latency_ms{0};
std::atomic<uint32_t> preview_age_us{0};
PreviewState photo_snapshot() {
  std::lock_guard<std::mutex> lock(photo_mutex);
  return photo_display;
}
bool preview_ready(uint64_t at) {
  const auto frame = preview_frame_at.load();
  return camera_preview && frame && at >= frame && at - frame < 1000;
}
void set_preview(bool on) {
  std::lock_guard<std::mutex> lock(photo_mutex);
#if PIKOO_MOMENTS
  snapshots.publish(0, nullptr);
#endif
  camera_preview = false;
  preview_frame_at = 0;
  if (!++photo_display.revision) ++photo_display.revision;
  photo_display.active = on;
  camera_active = on;
  page_changed();
}
#if PIKOO_LIVE_VIDEO
bool video_sharing() {
  const auto ticket = rtc_lens.load();
  return ticket && uploading && !muted && !voice_exit &&
         pikoo::live_media::last_sent == ticket;
}
#endif
