// SPDX-License-Identifier: Apache-2.0
#if PIKOO_LIVE_VIDEO
// Session owns all state transitions. The sender is the only consumer of
// the capture and control queues both before and after transport selection.
void release_peer_budget() { governor.release(Governor::Live); }
bool rtc_valid(uint32_t id) {
  return id==connection_epoch && rtc_enabled && tx_enabled && !net_down &&
      !overflow && !muted && !voice_exit && !stop_request && !local_wake_test();
}
bool rtc_allowed(uint32_t id,uint32_t epoch) {
  return rtc_valid(id) && uploading && voice_connected && stream_epoch==epoch;
}
bool rtc_frame(uint32_t id,pikoo::live_media::VideoOutput &output,uint32_t pts) {
  if (!rtc_valid(id) || !uploading || AudioPressure{}.defer_frame() ||
      !voice_connected || !camera_preview ||
      !display_ready || !module_seen || !camera_enabled || screen_sleep ||
      !board::lcd147::screen_visible()) return false;
  return pikoo::live_media::publish_preview(output,pts,rtc_lens.load(),rtc_lens);
}
void run_call(ControlMessage first) {
  using namespace pikoo::live_media;
  // Single sender, like the upload queue. Never a DMA or ISR buffer.
  static EXT_RAM_BSS_ATTR Upload microphone{};
  static EXT_RAM_BSS_ATTR OpeningAudio lead{};
  static CaptureCadence cadence;
  cadence={};
  static_assert(upload_samples==OpeningAudio::Samples);
  static std::atomic<uint64_t> hello_at{};
  static std::atomic<bool> guarding{};
  hello_at=0;
  guarding=false;
  lead.clear();
  stats.opening_peak_ms=0;
  stats.opening_pending_ms=0;
  Call call{
      agent_config.audio_rate,first.connection,rtc_valid,
      [](uint32_t id,std::string message) {
        std::lock_guard<std::mutex> lock(in_mutex);
        if (!rtc_valid(id)) return true;
        health.live_rx.beat(now());
        if (incoming.size()>=32) return false;
        incoming.push_back(std::move(message));
        signal_session();
        return true;
      },
      [](uint32_t id,const int16_t *data,unsigned n) {
        std::lock_guard<std::mutex> lock(in_mutex);
        if (!rtc_valid(id)) return true;
        health.live_rx.beat(now());
        uint32_t prompt=0;
        if (guarding) {
          if (!hello_at && std::any_of(data,data+n,[](int16_t x){return x>100 || x< -100;}))
            hello_at=now();
          // Tag at ingress. AFE may revoke the permit before Session drains
          // this packet. Keep the packet's duration even in that case.
          prompt=call_generation.load();
        }
        if (rtc_audio.size()>=48 || n>1920) return false;
        rtc_audio.push_back({std::vector<int16_t>(data,data+n),prompt});
        stats.rx_pending=rtc_audio.size();
        if (rtc_audio.size()>stats.rx_peak) stats.rx_peak=rtc_audio.size();
        signal_session();
        return true;
      },
      [](uint32_t id,std::string &out,bool &optional) {
        std::lock_guard<std::mutex> lock(tx_mutex);
        if (control_queue.empty() || !rtc_valid(id)) return false;
        auto next=std::move(control_queue.front());
        control_queue.pop_front();
        if (next.connection != id || next.start) return false;
        optional=next.optional;
        if (next.greeting) {
          if (!uploading || !opening.claim(call_generation, now())) return false;
          hello_at=0;
          lead.start(stream_epoch.load(),now());
          guarding=true;
          history.greeting(now(), false);
        }
        out=std::move(next.json);
        return true;
      },
      [](uint32_t id,int16_t *out,uint32_t late_ms,uint32_t &capture) {
        health.sender.beat(now());
        capture=0;
        const auto epoch=stream_epoch.load();
        if (!rtc_allowed(id,epoch)) {
          guarding=false;
          lead.clear();
          cadence={};
          stats.opening_pending_ms=0;
          return true;
        }
        const auto queued=uxQueueMessagesWaiting(upload_queue);
        if (cadence.retry(epoch,queued,lead.pending() || lead.waiting(),late_ms))
          return false;
        const bool have=cadence.read(epoch,queued) &&
                        xQueueReceive(upload_queue,&microphone,0)==pdTRUE &&
                        microphone.count==upload_samples && microphone.epoch==epoch;
        if (!queued && cadence.started() && !lead.pending() && !lead.waiting())
          ++stats.mic_starvations;
        const bool ready=lead.next(epoch,now(),hello_at.load(),!opening.valid(call_generation.load()),
                                   have && microphone.speech,have ? microphone.pcm : nullptr,out);
        guarding=lead.waiting();
        const unsigned buffered=lead.pending()*OpeningAudio::PeriodMs;
        if (buffered!=stats.opening_pending_ms) {
          stats.opening_pending_ms=buffered;
          if (buffered>stats.opening_peak_ms) stats.opening_peak_ms=buffered;
        }
        if (ready && rtc_allowed(id,epoch)) capture=epoch;
        return true;
      },
      rtc_allowed,[](unsigned samples){ ++upload_count; uploaded_samples+=samples; },rtc_frame,
      [](uint32_t id,const char *event,int code) {
        if (rtc_valid(id)) history.note(now(),event,code);
      }
  };
  health.sender.park();
  const auto result=pikoo::live_media::connect(agent_config,std::move(first.json),call);
  health.sender.beat(now());
  guarding=false;
  stats.opening_pending_ms=0;
  lead.clear();
  mbedtls_platform_zeroize(&lead,sizeof(lead));
  mbedtls_platform_zeroize(&microphone,sizeof(microphone));
  if (rtc_valid(call.id)) {
    if (call.fault_code) history.note(now(),"rtc_fault_code",call.fault_code);
    if (call.entered_chat) {
      history.note(now(),"rtc_audio_reports",int(stats.reports.load()));
      history.note(now(),"rtc_audio_peak_loss",int(stats.peak_loss.load()));
      history.note(now(),"rtc_video_reports",int(stats.video_rtp.reports.load()));
      history.note(now(),"rtc_video_peak_loss",int(stats.video_rtp.peak_loss.load()));
    }
    history.finish(now(),result);
    net_down=true;
  }
  signal_session();
}
#endif
