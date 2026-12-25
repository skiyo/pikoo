// SPDX-License-Identifier: Apache-2.0
// One latest preview, one access unit. Never pass a camera-owned buffer
// to the codec. Nothing accepts the full-resolution still or an album frame.
std::atomic<uint32_t> last_sent{}, congested{};
std::atomic<unsigned> fps{1};
namespace {
enum class Slot { Empty, Filling, Encode, Encoding, Ready, Sending };
struct Encoder {
  std::atomic<Slot> slot{Slot::Empty};
  uint32_t ticket=0, stamp=0;
  unsigned expires=0;
  Media codec;
};
std::mutex encoder_lock;
std::atomic<uint32_t> allowed{}, due{};
Encoder *encoder=nullptr;  // non-owning. Owned by encoder_task.
TaskHandle_t encoder_handle=nullptr;

void encoder_task(void *) {
  auto mem=heap_caps_malloc(sizeof(Encoder),external);
  auto enc=mem ? new(mem) Encoder : nullptr;
  bool running=enc && enc->codec.start_video(128,96);
  {
    std::lock_guard<std::mutex> lock(encoder_lock);
    if (running) encoder=enc;
    else congested=allowed.load();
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
    Slot expected=Slot::Encode;
    if (!s.compare_exchange_strong(expected,Slot::Encoding)) continue;
    const auto t=esp_timer_get_time();
    const bool good=allowed==enc->ticket && reduce_for_call(enc->codec.bars,75264) &&
                    enc->codec.compress_image(enc->stamp);
    stats.encode_us=uint32_t(esp_timer_get_time()-t);
    if (!good || allowed!=enc->ticket || uint32_t(ms()-enc->stamp)>=750) {
      if (allowed==enc->ticket && (!good || ++enc->expires>=3)) congested=enc->ticket;
      ++stats.dropped;
      s=Slot::Empty;
    } else s=Slot::Ready;
  }
  if (enc) {
    enc->~Encoder();
    mbedtls_platform_zeroize(enc,sizeof(Encoder));
    heap_caps_free(enc);
  }
  {
    std::lock_guard<std::mutex> lock(encoder_lock);
    encoder_handle=nullptr;
    if (allowed && running) congested=allowed.load();
  }
  vTaskDeleteWithCaps(nullptr);
}
}
void allow_preview(uint32_t ticket) {
  std::lock_guard<std::mutex> lock(encoder_lock);
  allowed=ticket;
  last_sent=0;
  due=0;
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
    congested=ticket;
  }
}
void offer_preview(uint32_t ticket,const Preview &p,uint64_t capture_ms) {
  ++stats.offered;
  const auto t=ms();
  const auto next=due.load();
  if (!ticket || allowed!=ticket || (next && int32_t(t-next)<0) ||
      uint32_t(t-capture_ms)>500 || !p.pixels || p.width!=224 || p.height!=168 ||
      p.stride!=448 || p.bytes!=75264) return;
  std::unique_lock<std::mutex> lock(encoder_lock,std::try_to_lock);
  if (!lock || !encoder || !encoder_handle || allowed!=ticket) return;
  Slot expected=Slot::Empty;
  if (!encoder->slot.compare_exchange_strong(expected,Slot::Filling)) return;
  ++stats.captured;
  encoder->ticket=ticket;
  encoder->stamp=uint32_t(capture_ms);
  memcpy(encoder->codec.bars,p.pixels,p.bytes);
  due=t+1000/std::clamp(fps.load(),1u,3u);
  encoder->slot=Slot::Encode;
  xTaskNotifyGive(encoder_handle);
}
bool publish_preview(void *handle,uint32_t pts,uint32_t ticket,const std::atomic<uint32_t> &current) {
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
  if (allowed==ticket && out->ticket==ticket && uint32_t(ms()-out->stamp)<750) {
    const auto t=ms();
    // The input task revokes the grant immediately, even before lens_tick.
    sent=current.load()==ticket && allowed.load()==ticket && send_picture(handle,out->codec.nal,out->codec.nal_size,pts);
    if (sent) { out->expires=0; ++stats.frames; last_sent=ticket; }
    if (!sent || ms()-t>40) { ++stats.slow; congested=ticket; }
  } else if (allowed==ticket && out->ticket==ticket && ++out->expires>=3) congested=ticket;
  if (!sent) ++stats.dropped;
  out->slot=Slot::Empty;
  return sent;
}
