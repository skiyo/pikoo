// SPDX-License-Identifier: Apache-2.0
// One latest preview, one access unit. Never pass a camera-owned buffer
// to the codec. Nothing accepts the full-resolution still or an album frame.
std::atomic<uint32_t> last_sent{}, congested{};
std::atomic<unsigned> fps{1};
namespace {
enum class Slot { Empty, Filling, Encode, Encoding, Ready, Sending };
enum class VideoFault { Unavailable=-4, Encode=-5, Transport=-7 };
// At one sample per second the sensor, LCD and software codec share the
// deadline. Never let a late sample tear down a healthy preview or peer.
constexpr unsigned FrameTargetMs=750, FrameLimitMs=1200;
void fail_video(uint32_t ticket,VideoFault reason) {
  if (!ticket) return;
  ++stats.video_errors;
  stats.video_fault=int(reason);
  congested=ticket;
}
struct Encoder {
  std::atomic<Slot> slot{Slot::Empty};
  uint32_t ticket=0, stamp=0, offered_at=0;
  unsigned expires=0, cooldown=0;
  bool reduced=false; // published with the slot, never shared with a later ticket
  Media codec;
  SceneSampler sampler;
  uint32_t generation=0;
  bool refresh=false;

  // The slot transfers ownership of the pacing state along with the image.
  // Back off only the remote samples. The viewfinder has its own clock.
  void back_off() { cooldown=2; }
  void expired() {
    ++stats.expired;
    back_off();
    if (expires<3 && ++expires==3) {
      // Leave the grant intact, but stop claiming that the remote view is
      // current. Only a fresh submission for this grant can relight it.
      uint32_t active=ticket;
      last_sent.compare_exchange_strong(active,0);
      ++stats.stale_runs;
    }
  }
  void delivered(unsigned elapsed,unsigned age) {
    expires=0;
    if (age>stats.frame_peak_ms) stats.frame_peak_ms=age;
    if (elapsed>stats.send_peak_ms) stats.send_peak_ms=elapsed;
    if (elapsed>40) ++stats.slow;
    if (age>=FrameTargetMs) ++stats.late;
    if (elapsed>40 || age>=FrameTargetMs) back_off();
    else if (cooldown) --cooldown;
  }
};
std::mutex encoder_lock;
std::atomic<uint32_t> allowed{}, grant_generation{};
Encoder *encoder=nullptr;  // non-owning. Owned by encoder_task.
TaskHandle_t encoder_handle=nullptr;

bool active(const Encoder &enc) {
  return allowed==enc.ticket && grant_generation==enc.generation;
}

// Only the codec task may inspect the reduced picture. Commit the new map
// when the sender accepts it, not when encoding finishes.
void encode_slot(Encoder &enc) {
  Slot expected=Slot::Encode;
  if (!enc.slot.compare_exchange_strong(expected,Slot::Encoding)) return;
  bool good=active(enc) && (enc.reduced || reduce_for_call(enc.codec.bars,75264));
  if (good && uint32_t(ms()-enc.stamp)<FrameLimitMs) {
    const auto t=esp_timer_get_time();
    const auto &rtp=stats.video_rtp;
    const unsigned feedback=rtp.pli+rtp.nack+rtp.peak_loss;
    const bool force=fps!=1 || last_sent!=enc.ticket || enc.expires || enc.cooldown;
    const auto decision=enc.sampler.inspect(enc.codec.bars,enc.stamp,feedback,force);
    const auto start=esp_timer_get_time();
    stats.sample_us=uint32_t(start-t);
    if (decision==SceneSampler::Decision::Skip && active(enc) &&
        uint32_t(ms()-enc.stamp)<FrameLimitMs) {
      ++stats.unchanged;
      enc.slot=Slot::Empty;
      return;
    }
    enc.refresh=decision==SceneSampler::Decision::Refresh;
    if (active(enc) && uint32_t(ms()-enc.stamp)<FrameLimitMs) {
      good=enc.codec.compress_image(enc.stamp);
      const auto elapsed=uint32_t(esp_timer_get_time()-start);
      stats.encode_us=elapsed;
      stats.encode_total_ms+=(elapsed+500)/1000;
      ++stats.encoded;
      if (good && active(enc) && uint32_t(ms()-enc.stamp)<FrameLimitMs) {
        enc.slot=Slot::Ready;
        return;
      }
    }
  }
  if (!active(enc)) ++stats.cancelled;
  else if (!good) fail_video(enc.ticket,VideoFault::Encode);
  else enc.expired();
  ++stats.dropped;
  enc.slot=Slot::Empty;
}

void run_encoder() {
  if (!allowed) return;
  auto mem=heap_caps_malloc(sizeof(Encoder),external);
  auto enc=mem ? new(mem) Encoder : nullptr;
  bool running=enc && enc->codec.start_video(128,96);
  {
    std::lock_guard<std::mutex> lock(encoder_lock);
    if (running) encoder=enc;
    else fail_video(allowed.load(),VideoFault::Unavailable);
  }
  while (running) {
    ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(250));
    auto &s=enc->slot;
    if (!allowed) {
      std::lock_guard<std::mutex> lock(encoder_lock);
      if (!allowed && s!=Slot::Sending && s!=Slot::Filling) {
        encoder=nullptr;
        break;
      }
    }
    encode_slot(*enc);
  }
  if (enc) {
    enc->~Encoder();
    mbedtls_platform_zeroize(enc,sizeof(Encoder));
    heap_caps_free(enc);
  }
}
void encoder_task(void *) {
  for (;;) {
    run_encoder();
    std::lock_guard<std::mutex> lock(encoder_lock);
    // Recovery may have granted a fresh lens while the previous codec was being
    // destroyed. Reuse this worker instead of failing the new generation.
    if (allowed && congested!=allowed) continue;
    encoder_handle=nullptr;
    break;
  }
  vTaskDeleteWithCaps(nullptr);
}
}
void allow_preview(uint32_t ticket) {
  std::lock_guard<std::mutex> lock(encoder_lock);
  ++grant_generation;
  allowed=ticket;
  last_sent=0;
  if (!ticket) {
    if (encoder_handle) xTaskNotifyGive(encoder_handle);
    return;
  }
  congested=0;
  if (encoder_handle) return;
  if (heap_caps_get_free_size(external)<2*1024*1024 ||
      xTaskCreatePinnedToCoreWithCaps(encoder_task,"live-h264",16384,nullptr,2,
          &encoder_handle,0,external)!=pdPASS) {
    encoder_handle=nullptr;
    fail_video(ticket,VideoFault::Unavailable);
  }
}
void offer_preview(uint32_t ticket,const Preview &p,uint64_t capture_ms) {
  ++stats.offered;
  const auto t=ms();
  if (!ticket || allowed!=ticket ||
      uint32_t(t-capture_ms)>500 || !valid_preview(p)) return;
  std::unique_lock<std::mutex> lock(encoder_lock,std::try_to_lock);
  if (!lock || !encoder || !encoder_handle || allowed!=ticket) return;
  Slot expected=Slot::Empty;
  if (!encoder->slot.compare_exchange_strong(expected,Slot::Filling)) return;
  if (encoder->ticket!=ticket || encoder->generation!=grant_generation) {
    encoder->generation=grant_generation.load();
    encoder->sampler.reset();
    encoder->expires=encoder->cooldown=0;
  } else {
    const auto interval=encoder->expires>=3 || media_pressure.space_frames(t) ? 2000u :
                        encoder->cooldown ? 1500u : 1000/std::clamp(fps.load(),1u,3u);
    if (uint32_t(t-encoder->offered_at)<interval) {
      encoder->slot=Slot::Empty;
      return;
    }
  }
  ++stats.captured;
  encoder->ticket=ticket;
  encoder->offered_at=t;
  encoder->stamp=uint32_t(capture_ms);
  // Only downsample an admitted QVGA frame. Its raw 153600 bytes would
  // overrun the private encoder buffer. The normal path stays a memcpy.
  encoder->reduced=p.width==320;
  if (encoder->reduced) reduce_rgb565<320>(p.pixels,encoder->codec.bars);
  else memcpy(encoder->codec.bars,p.pixels,p.bytes);
  encoder->slot=Slot::Encode;
  xTaskNotifyGive(encoder_handle);
}
bool publish_preview(VideoOutput &output,uint32_t pts,uint32_t ticket,const std::atomic<uint32_t> &current) {
  if (!ticket || allowed!=ticket) return false;
  Encoder *out;
  {
    std::unique_lock<std::mutex> lock(encoder_lock,std::try_to_lock);
    if (!lock || !(out=encoder)) return false;
    Slot expected=Slot::Ready;
    if (!out->slot.compare_exchange_strong(expected,Slot::Sending)) return false;
  }
  // The sender owns the slot until it returns from enqueue. The encoder
  // cannot exit or recycle the access unit while this lease is active.
  bool sent=false;
  const auto t=ms();
  const auto age=uint32_t(t-out->stamp);
  if (active(*out) && current==ticket && out->ticket==ticket && age<FrameLimitMs) {
    // The input task revokes the grant immediately, even before lens_tick.
    sent=current.load()==ticket && active(*out) && send_picture(output,out->codec.nal,out->codec.nal_size,pts);
    const auto elapsed=uint32_t(ms()-t);
    if (sent) {
      out->delivered(elapsed,age);
      ++stats.frames;
      if (current==ticket && active(*out)) {
        out->sampler.submitted();
        if (out->refresh) ++stats.refreshed;
        last_sent=ticket;
      }
    } else if (current==ticket && active(*out)) fail_video(ticket,VideoFault::Transport);
    else ++stats.cancelled;
  } else if (active(*out) && current==ticket && out->ticket==ticket) out->expired();
  else ++stats.cancelled;
  if (!sent) ++stats.dropped;
  out->slot=Slot::Empty;
  return sent;
}
