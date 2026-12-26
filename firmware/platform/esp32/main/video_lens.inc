// SPDX-License-Identifier: Apache-2.0
#if PIKOO_LIVE_VIDEO
// Session-owned. In particular a local preview cannot grant itself uplink.
using LiveShare=pikoo::live_media::Share;
LiveShare share;
// No timers, logging, memory allocation or locks in the two idle hooks.
static DRAM_ATTR std::atomic<unsigned> idle_pulse[2]{};
static bool IRAM_ATTR pulse0() { idle_pulse[0].store(1,std::memory_order_relaxed); return true; }
static bool IRAM_ATTR pulse1() { idle_pulse[1].store(1,std::memory_order_relaxed); return true; }
struct LensLoad {
  pikoo::live_media::IdlePressure cpu;
  bool registered[2]{};
  unsigned level=0;
  bool http_boosted=false;
  void schedule_http(bool grant) {
    if (!backend_handle || grant==http_boosted) return;
    http_boosted=grant;
    // Only this controller changes the worker's base priority. Capture,
    // playback, peer I/O, controls, display and encoder all preempt it.
    vTaskPrioritySet(backend_handle,tskIDLE_PRIORITY+(grant ? 1 : 0));
  }
  uint64_t sampled=0;
  uint32_t remaining=0;
  bool room=false;
  bool memory_ready(uint64_t at, bool entering) {
    // No heap walk on every audio/session tick. Always recheck before
    // starting a new encoder and keep queue pressure checks instantaneous.
    if (entering || !sampled || at-sampled>=100) {
      sampled=at;
      remaining=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
      constexpr auto psram=MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT;
      room=remaining>=32*1024 &&
           heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA)>=8192 &&
           heap_caps_get_free_size(psram)>2200000 &&
           (!entering || heap_caps_get_largest_free_block(psram)>=224*168*2+64);
    }
    return room;
  }
  void stop() {
    schedule_http(false);
    if (registered[0]) esp_deregister_freertos_idle_hook_for_cpu(pulse0,0);
    if (registered[1]) esp_deregister_freertos_idle_hook_for_cpu(pulse1,1);
    registered[0]=registered[1]=false;
    level=0;
    sampled=0;
    pikoo::live_media::media_pressure.busy_core=false;
    pikoo::live_media::media_pressure.background_http=false;
    pikoo::camera::ease_preview(false);
  }
  void start(uint64_t at) {
    stop();
    idle_pulse[0]=0;
    idle_pulse[1]=0;
    cpu.start(at);
    registered[0]=esp_register_freertos_idle_hook_for_cpu(pulse0,0)==ESP_OK;
    registered[1]=esp_register_freertos_idle_hook_for_cpu(pulse1,1)==ESP_OK;
  }
  unsigned sample(uint64_t at) {
    auto next=cpu.sample(at,idle_pulse[0].exchange(0),idle_pulse[1].exchange(0));
    pikoo::live_media::media_pressure.busy_core=cpu.sender_busy(at);
    if (!registered[0] || !registered[1]) next=2;
    // The second TLS stack competes for cache even on the other core.
    // Space remote samples, never the local viewfinder or the mic.
    const bool http=backend_http.load();
    pikoo::live_media::media_pressure.background_http=http;
    schedule_http(http && next<2 && cpu.http_room(at));
    if (next!=level) {
      pikoo::camera::ease_preview(next!=0);
      // Routine preview easing can otherwise evict the entire call opening.
      if (next==2) {
        const unsigned cores=(at-cpu.last[0]>=3500 ? 1u : 0u) |
                             (at-cpu.last[1]>=3500 ? 2u : 0u);
        history.note(at,"rtc_idle_missed",cores);
      }
      if (next==2 || level==2) history.note(at,"rtc_load",next);
      level=next;
    }
    return next;
  }
} lens_load;
uint32_t lens_session=0, announced_lens=0;
uint64_t preview_since=0, pressure_since=0;
// An AFE burst or a late RTP tick can temporarily queue several packets.
// Stop taking new encoder work and sending video immediately. Give audio
// a bounded period to catch up before stopping the sensor and losing consent.
struct AudioPressure {
  unsigned mic=uxQueueMessagesWaiting(upload_queue);
  unsigned speaker=pikoo::live_media::stats.rx_pending;
  bool defer_frame() const { return mic>=3 || speaker>=4; }
  bool queued() const { return mic>=3 || speaker>=8; }
  bool overloaded(uint64_t at) const {
    // Stop publishing immediately at defer_frame(). A proxy wait grows
    // the input queue even with a healthy encoder. Avoid powering down
    // the camera while that short burst drains. Keep all other limits.
    const bool draining=mic>=5 && speaker<8 &&
        pikoo::live_media::media_pressure.draining_write(uint32_t(at));
    if (mic>=(draining ? 16u : 8u) || speaker>=16) return true;
    if (!pressure_since) return false;
    const unsigned limit_ms=draining ? 640 : (mic>=5 || speaker>=8 ? 200 : 750);
    return at>=pressure_since+limit_ms;
  }
};
void release_video() {
  rtc_lens=0;
  pressure_since=0;
  pikoo::live_media::allow_preview(0);
}
void finish_lens() {
  if (!video_requested) return;
  video_requested=false;
  lens_toggle=false;
  release_video();
  lens_load.stop();
  share.end();
  if (camera_active) reset_photo();
}
void start_lens(uint64_t at) {
  if (!++lens_session) ++lens_session;
  announced_lens=0;
  lens_load.start(at);
  share.begin(lens_session,true);
  open_viewfinder(at);
  preview_since=at;
}
void lens_tick(uint64_t at) {
  using S=LiveShare::State;
  using namespace pikoo::live_media;
  if (!video_requested) {
    lens_toggle=false;
    return;
  }
  if (muted || voice_exit || stop_request || local_wake_test() || net_down) {
    finish_lens();
    return;
  }
  if (lens_toggle.exchange(false) && rtc_enabled && voice_connected) {
    release_video();
    if (!share.toggle(lens_session,true)) return;
    if (share.state()==S::Off) {
      if (camera_active) reset_photo();
      history.note(at,"rtc_camera_off");
      enqueue_control(R"({"type":"session.thinking.append","delegation_id":null,"content":"The camera is off. Previous video is history only."})");
    } else {
      open_viewfinder(at);
      preview_since=at;
    }
    return;
  }
  // DMA is persistent while preview is active. Check both the free and
  // contiguous internal budgets before spending any time on a video frame.
  const auto load=lens_load.sample(at);
  if (share.state()==S::Off) return;
  const bool entering=share.state()==S::Starting && uploading && voice_connected &&
                      rtc_enabled && round_policy.phase()==RoundPhase::Chat &&
                      preview_ready(at) && at>=preview_since && preview_frame_at>=preview_since &&
                      board::lcd147::screen_visible();
  const AudioPressure audio;
  const bool budget=load<2 && lens_load.memory_ready(at,entering);
  const bool healthy=budget && !audio.queued();
  if (share.state()==S::Suspended) {
    if (share.recover(lens_session,at,load==0 && healthy && voice_connected && photo_screen_ready())) {
      open_viewfinder(at);
      preview_since=at;
      history.note(at,"rtc_retry");
    }
    return;
  }
  if (!camera_active ||
      panel_recovery.pending() || !photo_screen_ready()) {
    const bool was_live = rtc_lens && voice_connected;
    release_video();
    share.off();
    if (was_live) enqueue_control(R"({"type":"session.thinking.append","delegation_id":null,"content":"Video stopped. All previous frames are history."})");
    if (camera_active) reset_photo();
    return;
  }
  const auto p=share.permit();
  if (!voice_connected || !rtc_enabled || round_policy.phase()!=RoundPhase::Chat || !uploading) return;
  if (healthy) pressure_since=0;
  else if (!pressure_since) pressure_since=at;
  const bool overloaded=!budget || audio.overloaded(at);
  if (overloaded && budget) {
    history.note(at,"rtc_mic_queue",audio.mic);
    history.note(at,"rtc_speaker_queue",audio.speaker);
  }
  if (entering) {
    if (overloaded) {
      share.overload(p);
      release_video();
      reset_photo();
      history.note(at,"rtc_voice_only");
      return;
    }
    if (audio.defer_frame()) return;
    if (!share.ready(p)) return;
    preview_since=at;
    const auto rev=photo_snapshot().revision;
    allow_preview(rev);
    rtc_lens=rev;
    history.note(at,"rtc_share",rev);
  }
  if (!share.sendable(p)) return;
  const auto ticket=rtc_lens.load();
  const uint32_t submitted=last_sent;
  if (ticket && submitted==ticket && share.sent(p) && announced_lens!=ticket) {
    announced_lens=ticket;
    history.note(at, "rtc_first_frame", ticket);
    enqueue_control(R"({"type":"session.thinking.append","delegation_id":null,"content":"A current camera view is available. Use only newly received frames. Do not describe them unless asked."})");
  } else if (ticket && announced_lens==ticket && !submitted) {
    announced_lens=0;
    history.note(at,"rtc_stale",ticket);
    enqueue_control(R"({"type":"session.thinking.append","delegation_id":null,"content":"The camera view is stale. Previous frames are history only. Keep listening."})");
  }
  const auto frame=preview_frame_at.load();
  if (frame>preview_since) preview_since=frame;
  if (overloaded || (ticket && congested==ticket) ||
      at>preview_since+1800) {
    const int cause=load==2 ? -3 : !budget ? int(lens_load.remaining) :
                    overloaded ? (audio.mic>=3 ? -8 : -9) :
                    ticket && congested==ticket ? int(stats.video_fault) : -2;
    share.overload(p);
    release_video();
    reset_photo();
    history.note(at,"rtc_pressure",cause);
    history.note(at,"rtc_voice_only");
    enqueue_control(R"({"type":"session.thinking.append","delegation_id":null,"content":"Video paused. Rely on speech, previous video is history."})");
  }
}
#endif
