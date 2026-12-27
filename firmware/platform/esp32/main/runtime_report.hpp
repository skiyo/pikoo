// SPDX-License-Identifier: Apache-2.0
// Included in the USB owner. Do not iterate tasks or banks of memory on the
// session thread. Snapshots contain no identifying strings or payload data.
bool runtime_report(const char *cmd) {
  using namespace pikoo::runtime;
  const bool perf = !strcmp(cmd,"perf status"), tasks = !strcmp(cmd,"tasks status");
  if (!perf && !tasks && strcmp(cmd,"heap status") && strcmp(cmd,"storage stats") &&
      strcmp(cmd,"audio stats") && strcmp(cmd,"network stats") && strcmp(cmd,"camera stats"))
    return false;
  auto o = pikoo::object();
  auto put = [&](const char *key, uint32_t n) { cJSON_AddNumberToObject(o.get(), key, n); };
  const auto s = available_resources();
  if (perf || tasks) {
    put("session_steps",session_steps);
    put("session_us",session_us.last);
    put("session_max_us",session_us.peak);
    put("receive_max_us",receive_max_us);
    put("session_p99_us",session_us.p99());
    put("key_max_us",key_dispatch_us.peak);
    put("key_p99_us",key_dispatch_us.p99());
    put("key_stop_p99_us",key_stop_us.p99());
    put("key_samples",key_dispatch_us.calls);
    put("key_bus_reads",button_read_us.calls);
    put("key_bus_errors",button_read_failures);
    put("key_bus_max_us",button_read_us.peak);
#if PIKOO_HAS_CAMERA && PIKOO_DRIVER_TCA9555
    put("i2c_wait_timeouts",bus_wait_timeouts);
    put("i2c_driver_timeouts",bus_driver_timeouts);
#endif
#if PIKOO_HAS_TOUCH
    put("touch_bus_errors",touch_read_failures);
    put("touch_deferred",touch_deferred);
    put("touch_bus_busy",touch_bus_busy); put("touch_deadlines",touch_deadlines);
    put("touch_reads",touch_us.calls); put("touch_max_us",touch_us.peak);
    put("touch_last_phase",touch_last_phase); put("touch_last_code",touch_last_code);
#endif
    put("stop_samples",key_stop_us.calls);
    put("sample_ms",uint32_t(now()));
#if PIKOO_DRIVER_JD9853
    put("panel_phase",panel_recovery.state.load());
    put("panel_retry",panel_recovery.tried.load());
#endif
    put("reserved_mask",governor.active());
    put("deferred",deferred);
    put("admission_denials",governor.denied);
    auto task = [&](const char *key, TaskHandle_t h) {
      if (!h) return;
      auto node = cJSON_AddObjectToObject(o.get(),key);
      cJSON_AddNumberToObject(node,"stack_free",uxTaskGetStackHighWaterMark(h));
#if CONFIG_FREERTOS_USE_TRACE_FACILITY
      TaskStatus_t state{};
      vTaskGetInfo(h,&state,pdFALSE,eInvalid);
      cJSON_AddNumberToObject(node,"state",state.eCurrentState);
#if CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS
      cJSON_AddNumberToObject(node,"runtime_ticks",state.ulRunTimeCounter);
#endif
#endif
    };
    task("session",session_handle); task("play",playback_handle);
    task("capture",capture_handle); task("process",process_handle);
    task("send",sender_handle); task("display",graphics_handle);
    task("backend",backend_handle);
    task("inputs",input_handle);
    task("usb",controls_handle);
    task("sqlite",static_cast<TaskHandle_t>(sqlite_task.load()));
#if PIKOO_HAS_SD
    task("sd",sd_worker);
#endif
    task("rgb",rgb_handle);
    put("session_parked",health.session.parked);
    put("screen_parked",health.display.parked);
    put("playback_parked",health.playback.parked);
#if PIKOO_HAS_CAMERA
#endif
  } else if (!strcmp(cmd,"heap status")) {
    put("internal_8bit",s.internal_free); put("internal_largest",s.internal_largest);
    put("dma_free",s.dma_free); put("dma_largest",s.dma_largest);
    put("internal_min",heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
    const auto failure = last_allocation_failure();
    put("psram_free",s.psram_free); put("dma_failures",failure.dma_count);
    put("last_failure_bytes",failure.bytes); put("last_failure_caps",failure.caps);
    put("allocation_failures",alloc_errors);
  } else if (!strcmp(cmd,"audio stats")) {
    {
      std::unique_lock<std::mutex> guard(play_mutex, std::try_to_lock);
      if (guard) {
        const auto bytes = playback.resident_bytes();
        guard.unlock();
        put("pcm_pool_bytes", bytes);
      }
    }
    put("decode_errors",decode_errors);
    put("buffer_ms",s.audio_buffer_ms); put("upload_frames",s.microphone_queue_depth);
    put("decode_max_us",decode_us.peak); put("queue_errors",audio_queue_errors);
    put("supply_gaps",supply_gaps); put("local_gaps",local_gaps);
    put("narration_refills",narration_refill_us.calls);
    put("narration_refill_us",narration_refill_us.last);
    put("gap_max_us",playback_gap_max_us); put("resample_max_us",resample_max_us);
    put("i2s_errors",board::playback_errors());
    put("rx_overruns",board::capture_overruns());
#if PIKOO_LIVE_VIDEO
    put("mic_starvations",pikoo::live_media::stats.mic_starvations);
    put("amplifier_retries",board::amplifier_retries());
#endif
  } else if (!strcmp(cmd,"network stats")) {
#if PIKOO_LIVE_VIDEO
    const auto &rtp=pikoo::live_media::stats;
    const auto &stages=rtp.stages;
    const auto usage=stages.usage.snapshot();
    put("rtc_ticket_ms",stages.ticket_ms);
    put("rtc_handshake_ms",stages.handshake_ms);
    put("rtc_ready_ms",stages.ready_ms);
    put("rtc_first_audio_ms",stages.first_audio_ms);
    put("rtc_first_voice_ms",stages.first_voice_ms);
    put("rtc_close_ms",stages.close_ms);
    put("rtc_close_ack",stages.close_ack);
    put("rtc_usage_valid",usage.available);
    put("rtc_usage_final",usage.final);
    if (usage.available) put("rtc_usage_ms",usage.ms);
    put("rtc_audio_reports",rtp.reports);
    put("rtc_video_unchanged",rtp.unchanged);
    put("rtc_video_refresh",rtp.refreshed);
    put("rtc_video_sample_us",rtp.sample_us);
    put("rtc_video_encoded",rtp.encoded);
    put("rtc_video_encode_ms",rtp.encode_total_ms);
    put("rtc_video_expired",rtp.expired);
    put("rtc_video_cancelled",rtp.cancelled);
    put("rtc_video_packets",rtp.video_rtp.packets);
    put("rtc_video_markers",rtp.video_rtp.markers);
    put("rtc_video_multi",rtp.video_rtp.multi);
    put("rtc_video_fu_parts",rtp.fu_parts);
    put("rtc_video_fragmented",rtp.fragmented_frames);
    put("rtc_video_largest",rtp.video_rtp.largest);
    put("rtc_video_over",rtp.video_rtp.over);
    put("rtc_video_repeated",rtp.video_rtp.repeated);
    put("rtc_video_gaps",rtp.video_rtp.gaps);
    put("rtc_video_reports",rtp.video_rtp.reports);
    put("rtc_video_loss",rtp.video_rtp.loss);
    put("rtc_video_peak_loss",rtp.video_rtp.peak_loss);
    put("rtc_video_fraction",rtp.video_rtp.fraction);
    put("rtc_video_through",rtp.video_rtp.through);
    put("rtc_video_covered",rtp.video_rtp.covered);
    put("rtc_video_nack",rtp.video_rtp.nack);
    put("rtc_video_pli",rtp.video_rtp.pli);
    put("rtc_audio_loss",rtp.loss);
    put("rtc_audio_peak_loss",rtp.peak_loss);
    put("rtc_audio_peak_behind",rtp.peak_behind);
    put("rtc_audio_peak_jitter_ms",rtp.peak_jitter_ms);
#endif
    auto net = [&](const char *name, Network &m) {
      auto node = cJSON_AddObjectToObject(o.get(), name);
      auto add = [&](const char *key, Duration &d) {
        if (d.calls) cJSON_AddNumberToObject(node,key,d.last);
      };
      cJSON_AddNumberToObject(node,"reused",m.reused.load());
      cJSON_AddNumberToObject(node,"http_status",m.status.load());
      cJSON_AddNumberToObject(node,"errors",m.errors.load());
      if (m.attempts) {
        cJSON_AddStringToObject(node,"route",m.proxied ? "proxy" : "direct");
        cJSON_AddNumberToObject(node,"attempts",m.attempts.load());
        cJSON_AddNumberToObject(node,"retries",m.retries.load());
        cJSON_AddNumberToObject(node,"elapsed_ms",m.elapsed_ms.load());
        cJSON_AddStringToObject(node,"stage",m.stage.load());
        if (m.errors) {
          cJSON_AddStringToObject(node,"last_fault",m.last_fault.load());
          cJSON_AddNumberToObject(node,"fault_code",m.fault_code.load());
        }
      }
      add("dns_us",m.dns); add("tcp_us",m.tcp); add("proxy_tls_us",m.proxy_tls);
      add("connect_us",m.tunnel); add("service_tls_us",m.service_tls);
      add("send_us",m.send); add("first_byte_us",m.first_byte); add("parse_us",m.parse);
    };
    net("live",live_net); net("backend",backend_net);
    if (ticket_net.attempts) net("ticket",ticket_net);
    if (search_net.attempts) net("search",search_net);
#if PIKOO_HAS_WIFI
    put("wifi_save_failures",pikoo::wifi::promotion_errors());
    put("wifi_order_pending",pikoo::wifi::promotion_pending());
#endif
    put("denied",governor.denied);
  } else if (!strcmp(cmd,"camera stats")) {
#if PIKOO_HAS_CAMERA
    put("first_frame_ms",preview_first_ms);
    put("fps_x10",preview_ready(now()) ? preview_fps_x10.load() : 0);
    put("decode_us",pikoo::camera::preview_decode_us());
    put("frame_wait_us",pikoo::camera::preview_wait_us());
    put("preview_frames",pikoo::camera::preview_frames());
    put("display_frames",preview_displayed);
    put("preview_width",preview_width);
    put("preview_height",preview_height);
    put("display_gap_samples",preview_gap_us.calls);
    put("display_gap_p95_us",preview_gap_us.percentile(95));
    put("display_gap_max_us",preview_gap_us.peak);
#if PIKOO_MOMENTS
    put("snapshot_frame",snapshot_stats.frame);
    put("snapshot_pending",snapshots.pending());
    put("snapshot_peak",snapshots.peak());
    put("snapshot_queued",snapshot_stats.queued);
    put("snapshot_saved",snapshot_stats.saved);
    put("snapshot_failed",snapshot_stats.failed);
    put("snapshot_uncertain",snapshot_stats.uncertain);
    put("snapshot_reverified",snapshot_stats.verified);
    put("photo_links_saved",snapshot_stats.linked);
    put("photo_links_skipped",snapshot_stats.unlinked);
    put("photo_links_waiting",snapshot_stats.waiting);
    put("snapshot_ms",snapshot_stats.latency);
    put("snapshot_write_ms",snapshot_stats.write_ms);
    cJSON_AddStringToObject(o.get(),"snapshot_error",snapshot_stats.error.load());
#endif
    put("sensor_to_lcd_us",preview_age_us);
    put("render_us",board::display_render_us());
    put("drops",pikoo::camera::preview_drops());
    if (auto *counts = cJSON_AddObjectToObject(o.get(), "rejected")) {
      using namespace pikoo::camera;
      for (size_t i = 0; i < size_t(Reject::None); ++i)
        cJSON_AddNumberToObject(counts, RejectNames[i], preview_rejected(Reject(i)));
    }
    put("resets",pikoo::camera::preview_resets());
    const auto preview = pikoo::camera::preview_stats();
    put("preview_ring_bytes",preview.ring_bytes);
    put("dma_waits",preview.dma_waits); put("direct_opens",preview.direct_opens);
    put("direct_drops",preview.direct_drops);
    put("last_width",preview.width); put("open_errors",preview.open_errors);
    put("native_retries",preview.native_retries); put("fallback_opens",preview.fallback_opens);
    cJSON_AddStringToObject(o.get(),"last_open_error",preview.open_error);
    cJSON_AddStringToObject(o.get(),"fallback_reason",preview.fallback_reason);
    put("transfer_us",board::display_transfer_us());
#else
    put("available",0);
#endif
  } else {
    put("read_max_us",read_us.peak); put("write_max_us",write_us.peak);
    put("session_backlog",pending); put("drafts_waiting",drafts);
    const auto at = now(), due = drain_at.load();
    put("worker_progress",storage_progress);
    put("drain_error",drain_failure);
    put("retry_ms",due>at ? uint32_t(due-at) : 0);
    put("drain_retries",drain_retries);
    put("jobs",storage_us.calls); put("failed",failed);
  }
  usb_diagnostic_line("PIKOO_RUNTIME " + pikoo::json(o.get()));
  return true;
}
