// SPDX-License-Identifier: Apache-2.0
// Exercise the actual one-slot sender. No RTOS, camera, microphone or network.
#include "live_call.hpp"
#include "video_output.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace pikoo::live_media {
using TaskHandle_t = void *;
constexpr unsigned external=1, pdTRUE=1, pdPASS=1;
uint32_t clock_ms=0, latency=0;
unsigned writes=0;
bool accepted=true, revoke_during_send=false;
std::atomic<uint32_t> grant{};
uint32_t ms() { return clock_ms; }
int64_t esp_timer_get_time() { return int64_t(ms())*1000; }
void *heap_caps_malloc(size_t n,unsigned) { return std::malloc(n); }
void heap_caps_free(void *p) { std::free(p); }
unsigned heap_caps_get_free_size(unsigned) { return 3000000; }
void mbedtls_platform_zeroize(void *p,size_t n) { std::memset(p,0,n); }
void vTaskDeleteWithCaps(void *) {}
void xTaskNotifyGive(void *) {}
unsigned pdMS_TO_TICKS(unsigned t) { return t; }
void ulTaskNotifyTake(unsigned,unsigned) { std::abort(); }
int xTaskCreatePinnedToCoreWithCaps(void(*)(void *),const char *,unsigned,void *,int,
                                   TaskHandle_t *,int,unsigned) { std::abort(); }
struct Media {
  uint8_t bars[75264]{}, nal[1]{};
  unsigned nal_size=1;
  bool start_video(unsigned,unsigned) { return true; }
  bool compress_image(uint32_t) { return true; }
};
bool send_picture(VideoOutput &,uint8_t *,unsigned,uint32_t) {
  ++writes;
  clock_ms+=latency;
  if (revoke_during_send) grant=0;
  return accepted;
}
#include "live_frames.inc"

void check_frames() {
  VideoOutput output;
  Encoder e;
  encoder=&e;
  encoder_handle=&e;
  clock_ms=414863;
  uint8_t raster[75264]{};
  const Preview frame{raster,sizeof(raster),448,224,168};
  auto open=[](unsigned id) { grant=id; allow_preview(id); };
  auto capture=[&] {
    offer_preview(grant,frame,ms());
    assert(e.slot==Slot::Encode);
    e.slot=Slot::Ready;
  };
  auto publish=[&](unsigned age,unsigned delay) {
    clock_ms+=age;
    latency=delay;
    const bool sent=publish_preview(output,ms(),e.ticket,grant);
    assert(e.slot==Slot::Empty);
    return sent;
  };
  // A fallback source must still reach Live. An enlarged copy would overwrite
  // the surface or guard bytes. Solid quadrants verify stride and byte order.
  open(22);
  static uint8_t large[320*240*2];
  for (unsigned y=0;y<240;++y) for (unsigned x=0;x<320;++x) {
    large[2*(y*320+x)] = y>=120 ? 0xf8 : 0x07;
    large[2*(y*320+x)+1] = x>=160 ? 0x1f : 0xe0;
  }
  const Preview q{large,sizeof large,640,320,240};
  auto bad=q;
  bad.bytes--; offer_preview(22,bad,ms());
  bad=q; bad.stride=448; offer_preview(22,bad,ms());
  bad=q; bad.height=168; offer_preview(22,bad,ms());
  offer_preview(21,q,ms());
  offer_preview(22,q,ms()-501);
  assert(e.slot==Slot::Empty);
  memset(e.codec.bars,0xa5,sizeof e.codec.bars);
  offer_preview(22,q,ms());
  assert(e.slot==Slot::Encode && e.reduced);
  for (unsigned y=0;y<96;++y) for (unsigned x=0;x<128;++x) {
    assert(e.codec.bars[2*(y*128+x)]==(y>=48 ? 0xf8 : 0x07));
    assert(e.codec.bars[2*(y*128+x)+1]==(x>=64 ? 0x1f : 0xe0));
  }
  for (size_t n=128*96*2;n<sizeof e.codec.bars;++n) assert(e.codec.bars[n]==0xa5);
  e.slot=Slot::Empty;
  offer_preview(22,q,ms());
  assert(e.slot==Slot::Empty);
  open(1);
  capture();
  assert(!e.reduced);
  // A successfully submitted first frame took 718 ms end to end. A slow
  // write must not make the next session tick turn off the camera.
  assert(publish(669,49));
  assert(last_sent==1 && !congested && stats.frames==1 && stats.slow==1 && !stats.video_errors);
  clock_ms+=300;
  offer_preview(1,frame,ms());
  assert(e.slot==Slot::Empty); // ease off, even though the normal period passed
  clock_ms=e.offered_at+1500;
  capture();
  assert(publish(570,40));
  clock_ms=e.offered_at+1500;
  capture();
  assert(publish(503,31));
  clock_ms=e.offered_at+1000;
  capture(); // two on-time submissions restore the normal cadence
  assert(publish(490,13) && stats.slow==1);
  for (unsigned i=0;i<100;++i) {
    clock_ms+=2000;
    capture();
    assert(publish(601,i%5==0 ? 65 : 8));
    assert(!congested && last_sent==1);
  }
  assert(stats.send_peak_ms==65 && stats.slow==21 && !stats.video_errors);
  const auto before=writes;
  clock_ms+=2000;
  capture();
  grant=0;
  assert(!publish(300,0) && !congested && writes==before);
  assert(stats.cancelled==1 && !stats.expired);
  open(3);
  // Reproduce the board incident: 743 ms encoding plus display time.
  for (unsigned age : {750u, 803u, 810u, 1199u}) {
    clock_ms+=2000;
    capture();
    assert(publish(age,33) && last_sent==3 && !congested);
  }
  assert(stats.late==4 && stats.frame_peak_ms==1199);
  for (unsigned i=0;i<12;++i) {
    clock_ms+=2000;
    capture();
    assert(!publish(1200,0) && writes==before+4);
    assert(!congested && last_sent==(i<2 ? 3u : 0u));
  }
  assert(stats.expired==12 && !stats.video_errors && stats.stale_runs==1);
  clock_ms=e.offered_at+1500;
  offer_preview(3,frame,ms());
  assert(e.slot==Slot::Empty);
  clock_ms+=500;
  capture();
  assert(publish(400,21) && last_sent==3 && !congested);
  open(5);
  capture();
  accepted=false;
  assert(!publish(200,4) && congested==5 && !last_sent);
  assert(stats.video_errors==1 && stats.video_fault==-7);
  open(7);
  capture();
  revoke_during_send=true;
  assert(!publish(320,80) && !congested && !last_sent && stats.video_errors==1);
  // A new grant must ignore both the previous pacing and any queued old picture.
  assert(stats.cancelled==2 && stats.expired==12);
  open(9);
  capture();
  open(11);
  accepted=true;
  revoke_during_send=false;
  assert(!publish_preview(output,ms(),11,grant) && !last_sent && !congested);
  clock_ms=UINT32_MAX-90;
  capture();
  assert(publish(400,40) && last_sent==11);
  clock_ms=e.offered_at+1000;
  capture();
  assert(publish(749,3) && !congested);
  // Drive the actual codec task's transition, including deliberate skips.
  const auto skipped=stats.unchanged.load(), sent=stats.frames.load();
  const auto lost=stats.dropped.load(), refreshed=stats.refreshed.load();
  open(30);
  auto sample=[&](const Preview &image,bool expected) {
    clock_ms+=1005;
    offer_preview(grant,image,ms());
    assert(e.slot==Slot::Encode);
    encode_slot(e);
    assert(e.slot==(expected ? Slot::Ready : Slot::Empty));
    if (expected) assert(publish(15,2));
  };
  for (unsigned i=0;i<9;++i) sample(frame,i==0 || i==1 || i==4 || i==7);
  assert(stats.unchanged==skipped+5 && stats.frames==sent+4);
  assert(stats.dropped==lost && stats.refreshed==refreshed+2);
  ++stats.video_rtp.pli;
  sample(frame,true);
  ++stats.video_rtp.nack;
  sample(frame,true);
  ++stats.video_rtp.peak_loss;
  sample(frame,true);
  sample(q,true); // real change
  sample(q,false);
  fps=2;
  sample(q,true);
  fps=1;
  clock_ms+=1100;
  offer_preview(grant,frame,ms());
  encode_slot(e);
  assert(e.slot==Slot::Ready);
  allow_preview(0);
  open(30); // diagnostics can reuse the same numeric ticket
  assert(!publish(0,0) && !last_sent);
  sample(q,true);
  sample(q,true);
  sample(q,false);
  clock_ms+=1100;
  offer_preview(grant,q,ms());
  assert(e.slot==Slot::Encode);
  const auto accounted=stats.unchanged.load();
  clock_ms+=1200;
  encode_slot(e);
  assert(e.slot==Slot::Empty && stats.unchanged==accounted && stats.expired==13);
  clock_ms+=2000;
  sample(q,true); // never mask recovery with a duplicate
  clock_ms+=1500;
  sample(q,true);
  clock_ms+=1100;
  offer_preview(grant,q,ms());
  allow_preview(0);
  encode_slot(e);
  assert(e.slot==Slot::Empty && !last_sent && !allowed);
  encoder=nullptr;
  encoder_handle=nullptr;
}
} // namespace pikoo::live_media
int main() {
  pikoo::live_media::check_frames();
  puts("Live frames: bounded skips, feedback, re-grants, pacing, stale frames, revocation and failures passed");
}
