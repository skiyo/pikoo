// SPDX-License-Identifier: Apache-2.0
// Real session, viewfinder and Live policies. The clock, hardware, transport
// and queues below are in-memory fixtures with no access to real devices.
#include "camera_companion.hpp"
#include "duplex_audio.hpp"
#include "opening_audio.hpp"
#include "pikoo_agent.hpp"
#include "pikoo_live_media.hpp"
#include "pikoo_pcmu.hpp"
#include <algorithm>
#include <cassert>
#include <iostream>
#include <mutex>
#include <vector>

namespace fixture {
#define PIKOO_HAS_CAMERA 1
#define PIKOO_LIVE_VIDEO 1
#define PIKOO_HAS_TOUCH 0
#define IRAM_ATTR
#define DRAM_ATTR
enum { ESP_OK=0, MALLOC_CAP_INTERNAL=1, MALLOC_CAP_8BIT=2, MALLOC_CAP_DMA=4, MALLOC_CAP_SPIRAM=8 };
unsigned esp_register_freertos_idle_hook_for_cpu(bool(*)(),int) { return ESP_OK; }
void esp_deregister_freertos_idle_hook_for_cpu(bool(*)(),int) {}
constexpr unsigned tskIDLE_PRIORITY=0;
unsigned backend_handle=1, http_rank=0, priority_writes=0;
std::atomic<bool> backend_http{};
void vTaskPrioritySet(unsigned handle,unsigned rank) {
  assert(handle==backend_handle && handle && rank<=1 && rank!=http_rank);
  http_rank=rank;
  ++priority_writes;
}
struct Heap {
  unsigned internal=64000, dma_block=16000, external=4000000, external_block=1000000;
} heap;
unsigned heap_caps_get_free_size(unsigned caps) {
  return caps&MALLOC_CAP_SPIRAM ? heap.external : heap.internal;
}
unsigned heap_caps_get_largest_free_block(unsigned caps) {
  return caps&MALLOC_CAP_SPIRAM ? heap.external_block : heap.dma_block;
}
unsigned upload_queue;
unsigned uxQueueMessagesWaiting(unsigned n) { return n; }
struct { void note(uint64_t,const char*,int=0) {} } history;
struct { bool pending() const {return false;} } panel_recovery;
void signal_display() {}
void page_changed() {}
void enqueue_control(const std::string &) {}
bool local_wake_test() {return false;}
namespace board {
unsigned brightness() {return 70;}
namespace lcd147 {
enum class Screen {Status};
void show_demo(Screen) {}
bool screen_visible() {return true;}
bool transfer_healthy() {return true;}
}
}
bool camera_enabled=true,display_enabled=true,display_ready=true,module_seen=true,screen_sleep=false;
uint64_t camera_hint_until=0, camera_button_feedback_until=0;
bool video_requested=false,voice_connected=false,rtc_enabled=true,uploading=false;
bool muted=false,voice_exit=false,stop_request=false,net_down=false;
std::atomic<bool> lens_toggle{};
std::atomic<uint32_t> rtc_lens{};
using RoundPhase=pikoo::camera_companion::Phase;
pikoo::camera_companion::Policy round_policy;
}
namespace pikoo::live_media {
struct { unsigned rx_pending=0; int video_fault=-7; } stats;
unsigned allowed=0,last_sent=0,congested=0;
void allow_preview(unsigned generation) {allowed=generation; last_sent=congested=0;}
}
namespace pikoo::camera {
void preview(bool) {}
void ease_preview(bool) {}
bool preview_retrying() {return false;}
}
namespace fixture {
#include "preview_state.inc"
#include "preview_controller.inc"
using namespace pikoo::live_media;
using namespace pikoo::camera_companion;
void backend_pressure() {
  // A busy HTTPS handshake must yield to either idle task before the video guard trips.
  lens_load.start(100);
  pulse0(); pulse1();
  assert(!lens_load.sample(110) && !http_rank);
  assert(!media_pressure.space_frames(110));
  backend_http=true;
  assert(!lens_load.sample(120) && http_rank);
  assert(media_pressure.space_frames(120));
  const auto writes=priority_writes;
  assert(!lens_load.sample(130) && priority_writes==writes);
  pulse0();
  assert(!lens_load.sample(589) && http_rank);
  assert(!lens_load.sample(590) && !http_rank);
  assert(media_pressure.space_frames(630));
  assert(lens_load.sample(710)==1 && !http_rank);
  assert(lens_load.sample(3610)==2 && !http_rank);
  pulse0(); pulse1();
  assert(!lens_load.sample(3900) && http_rank);
  backend_http=false;
  assert(!lens_load.sample(3910) && !http_rank);
  assert(!media_pressure.space_frames(3910));
  backend_http=true;
  lens_load.registered[0]=false;
  assert(lens_load.sample(3920)==2 && !http_rank);
  lens_load.start(4000);
  pulse0(); pulse1();
  assert(!lens_load.sample(4010) && http_rank);
  lens_load.stop();
  assert(!http_rank);
  assert(!media_pressure.space_frames(4010));
  backend_http=false;
}
void step(uint64_t t,bool frame=true) {
  pulse0(); pulse1();
  if (camera_active && frame) {
    camera_preview=true;
    preview_frame_at=t;
  }
  tick_preview(t);
  lens_tick(t);
}
void calls() {
  camera_worker=true;
  for (unsigned n=0;n<500;++n) {
    module_seen=true;
    voice_connected=uploading=muted=voice_exit=false;
    round_policy.connect(1,Prompt::Ringback);
    video_requested=true;
    start_lens(1);
    step(100);
    assert(camera_active && !allowed);
    voice_connected=true;
    assert(round_policy.live_ready(200)==Action::PlayConnected);
    step(220);
    assert(!allowed);
    round_policy.listen(900);
    step(910);
    assert(!allowed);
    uploading=true;
    step(920);
    assert(allowed && !video_sharing());
    unsigned first=allowed;
    last_sent=first;
    step(930);
    assert(video_sharing());
    last_sent=0; // Over-age video samples must not revoke a healthy camera.
    step(932);
    assert(allowed==first && !video_sharing() && camera_active && voice_connected && uploading);
    last_sent=first;
    step(934);
    assert(video_sharing() && allowed==first);
    auto old=share.permit();
    lens_toggle=true;
    step(940);
    assert(!allowed && !camera_active && !share.sendable(old));
    last_sent=first; // an old encode callback must never light the camera indicator
    lens_toggle=true;
    step(960);
    step(970,false);
    assert(!allowed);
    step(1000);
    assert(allowed && allowed!=first && !video_sharing());
    last_sent=allowed;
    step(1100);
    assert(video_sharing());
    const auto lens=allowed;
    upload_queue=4;
    step(1110);
    step(1510);
    assert(AudioPressure{}.defer_frame() && allowed==lens && camera_active);
    upload_queue=1;
    step(1520);
    assert(!AudioPressure{}.defer_frame() && allowed==lens && video_sharing());
    // Reproduce a blocked socket at 8 x 25 ms, then a ninth mic block.
    // Camera stays on. No new frame is allowed onto this stream.
    media_pressure.write_at=1521;
    upload_queue=3;
    step(1522);
    upload_queue=9;
    step(1750);
    assert(AudioPressure{}.defer_frame() && allowed==lens && camera_active);
    assert(!AudioPressure{}.overloaded(2161) && AudioPressure{}.overloaded(2162));
    stats.rx_pending=8;
    assert(AudioPressure{}.overloaded(1750));
    stats.rx_pending=0;
    upload_queue=16;
    assert(AudioPressure{}.overloaded(1750));
    upload_queue=0;
    step(1751);
    assert(allowed==lens && !AudioPressure{}.defer_frame());
    media_pressure.write_at=0;
    upload_queue=n%4==0 ? 4 : n%4==1 ? 5 : n%4==2 ? 8 : 0;
    stats.rx_pending=n%4==3 ? 8 : 0;
    const auto cutoff=upload_queue==8 ? 0 : upload_queue==4 ? 750 : 200;
    if (cutoff) {
      step(2500-cutoff);
      step(2499);
      assert(AudioPressure{}.defer_frame() && allowed==lens && camera_active);
    }
    step(2500);
    assert(!allowed && !camera_active && share.state()==Share::State::Suspended);
    upload_queue=0;
    stats.rx_pending=0;
    step(2600);
    step(7599);
    assert(!camera_active);
    step(7600);
    step(7700);
    assert(allowed);
    congested=allowed;
    step(7800);
    step(12000);
    step(18000);
    assert(!camera_active && !allowed && voice_connected && uploading);
    lens_toggle=true;
    step(18100);
    step(18200);
    assert(allowed);
    if (n%3==0) muted=true;
    else if (n%3==1) voice_exit=true;
    else module_seen=false;
    step(18300);
    assert(!allowed && !camera_active);
    finish_lens();
    assert(!round_policy.idle_due(20899,0,false,false,false));
    assert(round_policy.idle_due(20900,0,false,false,false));
    round_policy.standby();
  }
}
void low_memory() {
  // A healthy sample at 910 ms must not authorize a new encoder after
  // the heap fragments. Voice survives and K2 can try a fresh generation.
  for (int i=0;i<4;++i) {
    heap={};
    module_seen=video_requested=voice_connected=true;
    uploading=muted=voice_exit=stop_request=net_down=false;
    round_policy.connect(1,Prompt::Ringback);
    start_lens(1);
    assert(round_policy.live_ready(200)==Action::PlayConnected);
    round_policy.listen(900);
    step(910);
    if (i==0) heap.external_block=64000;
    if (i==1) heap.external=2100000;
    if (i==2) heap.dma_block=4096;
    if (i==3) heap.internal=30000;
    uploading=true;
    step(920);
    assert(!allowed && !camera_active && voice_connected && uploading);
    heap={};
    lens_toggle=true;
    step(950);
    step(990);
    assert(allowed && !video_sharing());
    last_sent=allowed;
    step(1020);
    assert(video_sharing());
    heap.dma_block=4096;
    step(1110);
    assert(!allowed && !camera_active && voice_connected && uploading);
    finish_lens();
    round_policy.standby();
  }
  heap={};
}
void openings() {
  Opening o;
  o.arm(77,100);
  assert(o.poll(77,3100,false) && !o.claim(77,3601));
  constexpr auto due=100+Opening::DelayMs;
  for (unsigned onset : {0u,500u,1000u,1490u,1500u,1510u}) {
    o.arm(42,100);
    if (onset>Opening::DelayMs) assert(o.poll(42,due,false));
    o.cancel(); // Speech is processed before dispatch in the same iteration.
    assert(!o.poll(42,due+onset,false) && !o.claim(42,due+20) && !o.sent(42));
  }
  o.arm(51,100);
  o.speech(51,140,512,true); // short transient after the local connected cue
  o.speech(51,172,512,false);
  assert(!o.poll(51,300,true));
  o.speech(51,due-1,512,true);
  assert(!o.poll(51,due,false) && o.poll(51,due+260,false));
  assert(o.claim(51,due+270) && o.take_skip()==Opening::Skip::None);
  o.overlap(50);
  assert(o.valid(51));
  o.speech(51,due+300,512,true);
  assert(o.yield(51,due+302) && !o.valid(51));
  o.arm(57,100);
  o.overlap(57);
  assert(o.poll(57,due,false) && o.claim(57,due));
  o.overlap(57);
  assert(o.yield(57,due+10) && !o.yield(57,due+11));
  o.arm(52,100);
  for (int i=0;i<4;++i) o.speech(52,400+32*i,512,true);
  assert(!o.poll(52,due,false) && o.take_skip()==Opening::Skip::Voice);
  o.arm(53,100);
  assert(o.poll(53,due,false));
  o.speech(53,due+1,512,true);
  assert(!o.claim(53,due+3) && o.take_skip()==Opening::Skip::Voice);
  for (unsigned i=1;i<=500;++i) {
    o.arm(i,100);
    assert(!o.poll(i,due-1,false));
    if (i%5==0) {o.cancel();assert(!o.poll(i,due,false));continue;}
    if (i%5==1) {assert(!o.poll(i,due,true));assert(o.poll(i,due+10,false));continue;}
    if (i%5==2) {assert(!o.poll(i,due+Opening::GraceMs+1,false));continue;}
    assert(o.poll(i,due,false) && !o.poll(i,due+1,false));
    assert(!o.claim(i-1,due+20)); // packet left in a queue from an earlier call
    if (i%5==3) {o.cancel();assert(!o.claim(i,due+20));continue;}
    assert(o.claim(i,due+20) && !o.claim(i,due+20));
    assert(o.pre_input(i,due+100) && o.first_audio() && !o.first_audio());
    o.cancel();
    assert(!o.pre_input(i,due+110) && o.yield(i,due+110) && !o.yield(i,due+120));
  }
}
}
void protocol() {
  using namespace pikoo;
  FamilyStore family([](const std::string &){return true;});
  std::vector<std::string> packets;
  bool accept=true;
  LiveAgent agent(family, {
      [&](const std::string &s){packets.push_back(s); return accept;},
      [](unsigned){}, [](const std::string &){}, [](int){assert(false);}});
  AgentConfig cfg;
  cfg.live.model="fixture";
  cfg.live.url="wss://fixture.invalid/live";
  cfg.language="zh-CN";
  agent.configure(cfg);
  agent.start(1,false,16000,true);
  assert(!packets.empty() && packets.front().find("long-press K3")!=std::string::npos);
  assert(packets.front().find("先听完整句")!=std::string::npos);
  assert(packets.front().find("日常口头问答")!=std::string::npos);
  assert(packets.front().find("按原顺序说出算式和结果")!=std::string::npos);
  assert(packets.front().find("听不清时只确认")!=std::string::npos);
  assert(packets.front().find("记忆或复杂推理时仍要委派")!=std::string::npos);
  assert(packets.front().find("Always delegate EVERY read or change")!=std::string::npos);
  agent.receive(R"({"type":"session.started","session":{"audio":{"format":{"type":"audio/pcm","rate":16000}}}})",2);
  for (auto &s:packets) assert(s.find("session.commentary.append")==std::string::npos);
  packets.clear();
  assert(agent.announce(false,false,true));
  assert(packets.size()==1 && packets.back().find("我在呀")!=std::string::npos);
  auto id=text(parse(packets.back()).get(),"event_id");
  agent.yield_opening();
  agent.yield_opening();
  assert(packets.size()==2 && packets.back().find("session.instructions.append")!=std::string::npos);
  agent.receive("{\"type\":\"error\",\"error\":{\"client_event_id\":\""+id+"\"}}",4);
  assert(agent.announce(true,false,true));
  assert(packets.back().find("第三")!=std::string::npos);
  accept=false;
  assert(!agent.announce(false,false,true));
  accept=true;
  packets.clear();
  agent.start(5,false,16000,true,true);
  assert(!packets.empty() && packets.front().find("先听完整句")==std::string::npos);
  packets.clear();
  cfg.language="en-US";
  agent.configure(cfg);
  agent.start(6,false,16000,true);
  assert(!packets.empty() && packets.front().find("先听完整句")==std::string::npos);
}
void duplex_signal() {
  using namespace pikoo::live_media;
  {
    duplex::EchoFrames history;
    const auto check = [&](uint32_t stream, unsigned n, int ref, bool protected_band) {
      const auto b=history.fetch(stream,n,{901,false});
      assert(b.reference==ref && b.separated==protected_band);
    };
    // First result belongs to the silence primer. Future reference values
    // must never suppress the start of a word already inside the AFE.
    history.publish(1,512,{33,true});
    history.publish(1,512,{1023,false});
    check(1,512,901,false);
    check(1,512,33,true);
    check(1,512,1023,false);
    for (unsigned i=0;i<12;++i) history.publish(1,512,{420,true});
    check(1,512,901,false);
    check(1,512,901,false);
    history.publish(2,256,{50,true});
    check(2,512,901,false);
    check(2,512,901,false);
    history.publish(3,512,{222,true});
    check(3,256,901,false);
    check(3,512,901,false);
    check(4,512,901,false);
    for (unsigned i=0;i<65536;++i) {
      history.publish(4,512,{float(i%32769),bool(i%2)});
      check(4,512,i%32769,i%2);
    }
  }
  {
    int16_t pair[]{-13,45,13300,-32768};
    duplex::reserve_headroom(pair,2);
    assert(pair[0]==-13 && pair[1]==45 && pair[2]==13300 && pair[3]==-32768);
    int16_t hot[]{-32768,16384,8192,-4096,0,0};
    duplex::reserve_headroom(hot,3);
    assert(hot[0]==-13300 && hot[1]==6650 && hot[2]==3325 && hot[3]==-1662);
    assert(!hot[4] && !hot[5]);
  }
  GreetingClock clock;
  assert(!clock.recent(0,0) && !clock.recent(1,0));
  clock.mark(7,UINT32_MAX-49);
  assert(clock.recent(7,110) && !clock.recent(7,111) && !clock.recent(8,5));
  ReplyClock duck;
  duck.mark(9,UINT32_MAX-80);
  assert(duck.recent(9,143) && !duck.recent(9,144) && !duck.recent(10,10));
  auto tone=[](unsigned i,unsigned hz,float amplitude,unsigned rate=16000) {
    return int16_t(amplitude*std::sin(6.283185307179586*hz*i/rate));
  };
  constexpr unsigned n=512;
  int16_t in[n],out[n],pair[2*n],scratch[n];
  auto rms=[](const int16_t *s,unsigned first=0) {
    double power=0;
    for (unsigned i=first;i<n;++i) power+=float(s[i])*s[i];
    return std::sqrt(power/(n-first));
  };
  {
    duplex::ReplyLevel speaker;
    duplex::ReplyOverlap detector;
    // Synthesize a changing far-end signal, with power supply hum on
    // the microphone. No local interjection, no duck or mic replacement.
    for (unsigned frame=0;frame<500;++frame) {
      for (unsigned i=0;i<n;++i) {
        const auto j=frame*n+i;
        out[i]=tone(j,250,9000)+tone(j,1250,3700)+tone(j,2600,1700)+tone(j,6850,4000);
      }
      speaker.render(4,out,n,false);
      for (unsigned i=0;i<n;++i) {
        pair[2*i]=in[i]=out[i]+tone(frame*n+i,50,1000);
        pair[2*i+1]=out[i]/5;
      }
      assert(!detector.detect(4,pair,n,scratch,rms(in),rms(out)/5,false));
      assert(!detector.isolated());
      for (unsigned i=0;i<n;++i) assert(pair[2*i]==in[i] && pair[2*i+1]==out[i]/5);
    }
    // A brief warm-up allows for the filters' own impulse response.
    for (unsigned i=0;i<n;++i) in[i]=tone(i,1250,7000);
    auto render=[&](unsigned id,bool attenuate) {
      std::copy_n(in,n,out);
      speaker.render(id,out,n,attenuate);
      return rms(out,128);
    };
    const auto body=render(11,false);
    // Allow the specified 0.32 dB passband ripple plus quantization.
    assert(body>0.95*rms(in) && body<1.01*rms(in));
    assert(render(11,true)<25);
    const auto fade=render(11,false);
    assert(fade>200 && fade<1500);
    for (int i=0;i<4;++i) render(11,false);
    assert(std::abs(render(11,false)-body)<20);
    assert(render(11,true)<25 && std::abs(render(12,false)-body)<20);
    for (auto f : {250,450,480,700,1000,1600,2450,6600}) {
      // Carry the phase through block boundaries. Resetting it every
      // 512 samples introduces an impulse with energy in every band.
      double energy=0;
      for (unsigned block=0;block<4;++block) {
        for (unsigned i=0;i<n;++i) in[i]=tone(block*n+i,f,7000);
        energy=render(f,false);
      }
      if (f<500 || f>6000) assert(energy<35);
      else assert(energy>0.94*rms(in) && energy<1.02*rms(in));
    }

    // A loud reply produced a 15k RMS speaker return with about 190 RMS
    // of high-band distortion. Do not treat that as a second talker.
    for (unsigned frame=0;frame<4;++frame) {
      for (unsigned i=0;i<n;++i) {
        pair[2*i]=in[i]=tone(i,1250,21300)+tone(i,7000,275);
        pair[2*i+1]=tone(i,1250,2300);
      }
      assert(!detector.detect(17,pair,n,scratch,rms(in),1630,false));
      assert(!detector.isolated());
      for (unsigned i=0;i<n;++i) assert(pair[2*i]==in[i]);
    }

    // Keep a weak first candidate without muting the reply. Only a
    // confirmed second block in this same call may lower the speaker.
    auto voice=[&](unsigned id,unsigned hz,float amplitude,float ref,bool lower=false) {
      for (unsigned i=0;i<n;++i) {
        pair[2*i]=in[i]=tone(i,hz,amplitude);
        pair[2*i+1]=int16_t(ref);
      }
      return detector.detect(id,pair,n,scratch,rms(in),ref,lower);
    };
    assert(!voice(21,250,230,180) && detector.isolated());
    assert(!voice(22,250,230,180) && detector.isolated());
    assert(voice(22,250,230,180) && detector.isolated());
    for (unsigned i=0;i<n;++i) {
      assert(!pair[2*i+1]);
      out[i]=pair[2*i];
    }
    assert(rms(out)>900);
    // Fast fricative. Check that the energy moved inside the codec's
    // passband before decimation, without waiting for the next block.
    assert(voice(23,7000,150,530) && detector.isolated());
    double dot=0,cross=0;
    for (unsigned i=0;i<n;++i) {
      assert(!pair[2*i+1]);
      dot+=pair[2*i]*std::sin(6.283185307179586*3000*i/16000);
      cross+=pair[2*i]*std::cos(6.283185307179586*3000*i/16000);
    }
    assert(std::hypot(dot,cross)>n*85 && std::hypot(dot,cross)<n*170);
    // An actual overlapping syllable still had a DAC reference three
    // capture frames *after* the trigger. The fourth frame contained the
    // vowel. Letting it enter ordinary far-end suppression punched a hole
    // in the middle of the syllable. A fifth frame must not extend this
    // isolation indefinitely, even if the far end never goes quiet.
    for (auto ref : {914,649,367}) {
      assert(voice(23,250,360,ref,true));
      assert(detector.isolated());
      for (unsigned i=0;i<n;++i) {
        out[i]=pair[2*i];
        assert(pair[2*i+1]==0);
      }
      assert(rms(out)>900);
    }
    assert(voice(23,250,360,200,true) && !detector.isolated());
    for (unsigned i=0;i<n;++i) assert(pair[2*i+1]==200);
    assert(!voice(24,250,900,0));
    assert(!detector.isolated());
    for (unsigned i=0;i<n;++i) assert(pair[2*i]==in[i]);
    // Once the speaker is quiet, a soft final consonant can still be
    // entirely above the telephone codec's Nyquist limit. Keep the
    // original input and add a small translated component. A weak
    // electronic hiss cannot do the same or request attenuation.
    for (auto hz : {300,1800,3450,7000}) {
      const bool high=hz==7000;
      assert(!voice(30,hz,80,0) && !detector.isolated());
      // The high-pass filter rotates phase. Measure both quadratures
      // so a phase change cannot be mistaken for a missing component.
      double in_band=0, quadrature=0;
      for (unsigned i=0;i<n;++i) {
        assert(pair[2*i+1]==0);
        if (!high || (i&1)) assert(pair[2*i]==in[i]);
        const double phase=6.283185307179586*3000*i/16000;
        in_band+=(pair[2*i]-in[i])*std::sin(phase);
        quadrature+=(pair[2*i]-in[i])*std::cos(phase);
      }
      if (high) {
        const double magnitude=std::hypot(in_band,quadrature);
        assert(magnitude>n*15 && magnitude<n*19);
      }
    }
    // Verify the actual telephone-band signal. A louder fricative must
    // not become a full-volume second onset after downsampling. Keep
    // weak but genuine consonants audible above the quantization floor.
    for (int amplitude : {12,24,80,320,1800}) {
      assert(!voice(30,7000,amplitude,0) && !detector.isolated());
      for (unsigned i=0;i<n;++i) out[i]=pair[2*i];
      Pcmu codec;
      uint8_t payload[n/2];
      assert(codec.pack(out,n,payload,n/2));
      double power=0;
      constexpr unsigned skip=56; // Let both filters settle.
      for (unsigned i=skip;i<n/2;++i) {
        const double x=Pcmu::decode(payload[i]);
        power+=x*x;
      }
      const double decoded=std::sqrt(power/(n/2-skip));
      if (amplitude==12) assert(decoded<2);
      else if (amplitude==24) assert(decoded>6 && decoded<14);
      else assert(decoded>15 && decoded<25);
    }
    assert(!voice(30,7000,12,0));
    for (unsigned i=0;i<n;++i) assert(pair[2*i]==in[i]);
    for (int i=0; i<16; ++i) assert(voice(24,250,12000,0,true));
    assert(!voice(24,250,12000,0,true));
    for (unsigned i=0;i<n;++i) assert(std::abs(int(pair[2*i]))<=13300);
    // A sustained mechanical tone or clipped return can still register
    // as overlap after the gain drops. Do not restart the budget for it.
    assert(voice(31,250,1200,90));
    for (int i=0;i<16;++i) assert(voice(31,250,1200,90,true));
    for (int i=0;i<64;++i) assert(!voice(31,250,1200,90,true));
    assert(voice(32,250,1200,90));
    assert(!detector.detect(25,pair,n+1,scratch,500,500,false));
    assert(!detector.detect(25,pair,0,scratch,500,500,false));
    // A low-level far-end hiss for two blocks must not drop the reply.
    for (int i=0; i<4; ++i) {
      assert(!voice(26,7000,48,35));
      assert(!detector.isolated());
    }
  }
  duplex::Hello filter;
  unsigned call=0;
  for (unsigned rate : {16000u,24000u}) for (unsigned hz : {250u,1800u,6600u}) {
    for (unsigned i=0;i<n;++i) in[i]=out[i]=tone(i,hz,12000,rate);
    filter.render(0,rate,out,n);
    filter.render(1,8000,out,n);
    assert(std::equal(in,in+n,out));
    ++call;
    filter.render(call,rate,out,n/2);
    filter.render(call,rate,out+n/2,n/2);
    const double ratio=rms(out,128)/rms(in,128);
    assert(hz==1800 ? ratio>.36 && ratio<.42 : ratio<.08);
  }
  duplex::NearVoice near;
  for (unsigned i=0;i<n;++i) {
    pair[2*i]=in[i]=tone(i,1800,1500);
    pair[2*i+1]=tone(i,1800,180);
  }
  assert(!near.separate(7,pair,n,scratch,1060,0));
  assert(!near.separate(8,pair,n+1,scratch,1060,125));
  for (unsigned i=0;i<n;++i)
    assert(in[i]==pair[2*i] && pair[2*i+1]==tone(i,1800,180));
  assert(!near.separate(7,pair,n,scratch,1060,125));
  for (unsigned i=0;i<n;++i) {
    pair[2*i]=in[i]+tone(i,250,600);
    pair[2*i+1]=tone(i,1800,180);
  }
  assert(near.separate(8,pair,n,scratch,1150,125));
  double dot=0,xx=0,yy=0;
  for (unsigned i=0;i<n;++i) {
    assert(!pair[2*i+1]);
    const double x=tone(i,250,600), y=pair[2*i];
    xx+=x*x; yy+=y*y; dot+=x*y;
  }
  assert(dot>.94*std::sqrt(xx*yy));
  // A 6.6 kHz component on the mic would otherwise be lost twice:
  // first to echo separation, then at the 8 kHz PCMU sampling boundary.
  // Keep a bounded 2.6 kHz component without a greeting cancellation.
  // The same board measured <3 RMS above 5700 Hz playing its hello
  // alone, but 13–20 RMS for a soft overlapping /s/. The total mic
  // signal can exceed 2300 RMS in both cases. Test at the codec output.
  for (int amplitude : {0,4,20,28,55,9000}) {
    for (unsigned i=0;i<n;++i) {
      pair[2*i]=tone(i,1800,3300)+tone(i,6600,amplitude);
      pair[2*i+1]=tone(i,1800,180);
    }
    assert(!near.separate(++call,pair,n,scratch,amplitude>100 ? 6780 : 2330,125));
    for (unsigned i=0;i<n;++i) in[i]=pair[2*i];
    duplex::SpeechLevel onset;
    assert(!onset.apply(1,in,out,n,true,125,true,true));
    Pcmu codec;
    uint8_t payload[n/2];
    assert(codec.pack(out,n,payload,n/2));
    double re=0,im=0;
    for (unsigned i=56;i<n/2;++i) {
      const auto x=Pcmu::decode(payload[i]);
      const double phase=6.283185307179586*2600*i/8000;
      re+=x*std::cos(phase);
      im+=x*std::sin(phase);
    }
    const double voice=std::hypot(re,im)/100;
    assert(amplitude>=20 ? (voice>120 && voice<800) : voice<10);
  }
  {
    duplex::SpeechLevel protection;
    // A measured 16-count start of far speech used to inherit 26x
    // near-voice gain. Check the initial 5 ms as well as the body.
    for (unsigned i=0;i<n;++i) in[i]=tone(i,250,220);
    assert(protection.apply(2,in,out,n,true,0,false));
    assert(rms(out,80)>3500);
    for (unsigned i=0;i<n;++i) in[i]=tone(i,1860,225);
    assert(!protection.apply(2,in,out,n,true,16,false));
    assert(rms(out)<50);
    for (unsigned i=0;i<80;++i) assert(std::abs(int(out[i]))<=80);
    // A quiet tail does not earn an extra vote for speech. Hold at a
    // bounded gain, then return to the ordinary noise floor.
    for (unsigned i=0;i<n;++i) in[i]=tone(i,250,220);
    assert(protection.apply(3,in,out,n,true,1,false));
    for (unsigned i=0;i<n;++i) in[i]=tone(i,250,50);
    assert(!protection.apply(3,in,out,n,false,1,false));
    assert(rms(out,80)>220 && rms(out,80)<840);
    for (int i=0;i<5;++i) assert(!protection.apply(3,in,out,n,false,1,false));
    assert(rms(out,80)<70);
  }
  duplex::SpeechLevel level;
  for (unsigned i=0;i<n;++i) in[i]=tone(i,250,240);
  assert(level.apply(1,in,out,n,true,0,false));
  assert(rms(out,80)>3800 && rms(out,80)<4800);
  assert(!level.apply(2,in,out,n,true,100,false));
  assert(rms(out,80)<200);
  assert(!level.apply(3,in,out,n,true,100,true));
  assert(rms(out,80)>3800);
  // A soft spoken vowel overlaps the end of the greeting. The clock
  // expires before the far-end detector. Do not punch a hole in the word.
  for (unsigned block=0;block<6;++block) {
    for (unsigned i=0;i<n;++i) in[i]=tone(i+block*n,340,1150);
    level.apply(11,in,out,n,true,block==0 ? 90 : 0,block==0);
    assert(rms(out,80)>3400);
  }
  level.apply(11,in,out,n,true,90,false);
  assert(rms(out,80)<1100);
  level.apply(11,in,out,n,true,90,true);
  assert(rms(out,80)>3400);
  level.apply(12,in,out,n,true,90,false);
  assert(rms(out,80)<1100);
  for (unsigned i=0;i<n;++i) in[i]=tone(i+16,250,31000);
  level.apply(3,in,out,n,true,0,false);
  for (const auto x:out) assert(std::abs(int(x))<=27301);
  for (unsigned i=0;i<n;++i) in[i]=tone(i,340,8000);
  assert(level.apply(10,in,out,n,true,0,false));
  assert(rms(out,128)>3980 && rms(out,128)<4800);
  for (unsigned i=0;i<n;++i) in[i]=tone(i,250,20);
  assert(!level.apply(4,in,out,n,false,0,false));
  assert(rms(out)<20);
  // The softest syllables need spectral balance, not extra VAD votes.
  // Equal-amplitude tones test the response independently of the AGC.
  for (unsigned i=0;i<n;++i) in[i]=tone(i,340,80);
  assert(!level.apply(5,in,out,n,true,0,false));
  assert(rms(out,80)<110);
  for (unsigned i=0;i<n;++i) in[i]=tone(i,340,450)+tone(i,1800,450);
  assert(level.apply(6,in,out,n,true,0,false));
  auto amplitude=[&](unsigned hz) {
    double c=0,s=0;
    for (unsigned i=112;i<n;++i) {
      const double phase=6.283185307179586*hz*i/16000;
      c+=out[i]*std::cos(phase);
      s+=out[i]*std::sin(phase);
    }
    return std::hypot(c,s);
  };
  const auto ratio=amplitude(340)/amplitude(1800);
  assert(ratio>1.55 && ratio<1.85);
  std::fill_n(in,n,0);
  assert(!level.apply(7,in,out,n,false,0,false));
  assert(!rms(out)); // No filter tail from the preceding microphone.

  pikoo::camera_companion::Opening opening;
  opening.arm(8,100);
  assert(opening.poll(8,1600,false) && opening.claim(8,1600));
  // A weak high-band sound after dispatch must not cancel a pending
  // greeting, even if the AFE's speech indicator stays high for 192 ms.
  for (unsigned block=0;block<6;++block) {
    for (unsigned i=0;i<n;++i) in[i]=tone(i,2800,240);
    const bool speech=level.apply(8,in,out,n,true,0,false,true);
    assert(!speech && rms(out,80)>100 && rms(out,80)<850);
    opening.speech(8,1700+32*block,n,speech);
  }
  assert(opening.valid(8));
  for (unsigned i=0;i<n;++i) in[i]=tone(i,250,185);
  const bool vowel=level.apply(8,in,out,n,true,0,false,true);
  assert(vowel && rms(out,80)>3000);
  opening.speech(8,1892,n,vowel);
  assert(!opening.valid(8));
  for (unsigned i=0;i<n;++i) in[i]=tone(i,2800,240);
  assert(level.apply(9,in,out,n,true,0,false,false));
  assert(rms(out,80)>3200);
}

// A 512-sample AFE fetch does not coincide with each 640-sample upload.
// Sweep all phases and alternate 0/8 ms of fetch scheduling delay.
void capture_cadence() {
  using namespace pikoo::live_media;
  CaptureCadence pace;
  unsigned stream=0;
  for (unsigned offset=0;offset<OpeningAudio::PeriodMs;++offset) {
    ++stream;
    unsigned next=32, fetched=0, sent=0;
    assert(!pace.read(stream,0) && !pace.started());
    for (unsigned tick=0; tick<500; ++tick) {
      const unsigned now=offset+tick*OpeningAudio::PeriodMs;
      while (next+((next/32)%2)*8<=now) {
        next+=32;
        fetched+=512;
      }
      const unsigned queued=fetched/OpeningAudio::Samples-sent;
      if (pace.read(stream,queued)) {
        assert(queued && queued<=3);
        ++sent;
      } else {
        assert(!sent && now<120);
      }
    }
    assert(sent>=497);
  }
  // Resume a starved stream immediately. A new generation cannot inherit
  // readiness or introduce a second fill delay when already backlogged.
  for (unsigned lag=0;lag<40;++lag) {
    assert(pace.retry(stream,0,false,lag)==(lag<24));
    assert(!pace.retry(stream,0,true,lag));
    assert(!pace.retry(stream,1,false,lag));
    assert(!pace.retry(stream+1,0,false,lag));
  }
  assert(!CaptureCadence{}.retry(stream,0,false,0));
  // A late AFE fetch arrived at 21–22 ms during concurrent HTTPS setup.
  // If it arrives during the same tick, send it once, before any new video.
  assert(pace.retry(stream,0,false,21));
  assert(!pace.retry(stream,1,false,22) && pace.read(stream,1));
  assert(!pace.read(stream,0) && pace.started());
  assert(pace.read(stream,1));
  assert(!pace.read(stream+1,1) && pace.read(stream+1,1));
  assert(pace.read(stream+2,2) && !pace.read(0,4));
}

// Feed the production sender's 40 ms tick, including the gap between an
// acoustic onset and an AFE decision. Check every sample, not just the count.
void opening_audio() {
  pikoo::live_media::FrontEndPrimer primer;
  primer.arm(512);
  assert(primer.skip(512)==512);
  primer.arm(256); // A new call replaces an interrupted priming run.
  assert(primer.skip(640)==640);
  assert(primer.skip(512)==384 && primer.skip(512)==0);
  using Audio=pikoo::live_media::OpeningAudio;
  static Audio ring;
  int16_t in[Audio::Samples]{}, out[Audio::Samples]{};
  constexpr unsigned period=Audio::PeriodMs;
  static_assert(sizeof(Audio)<100*1024);
  // A late hello used to lose most of its protection to the connection's
  // no-reply deadline. Check both the late and missing-reply cases.
  const uint64_t deadline=1000+Audio::TimeoutMs;
  for (const auto reply:{deadline-1, uint64_t{0}}) {
    ring.start(27,1000);
    const uint64_t release=reply ? reply+Audio::ReplyMs : deadline;
    in[0]=1234;
    assert(!ring.next(27,deadline-200,0,true,true,in,out));
    assert(!ring.next(27,release-1,reply,true,false,nullptr,out));
    assert(ring.next(27,release,reply,true,false,nullptr,out));
    assert(out[0]==1234 && !ring.pending());
  }
  // A continuous word stream must still advance even if the peer disappears.
  ring.start(28,1000);
  for (unsigned i=1;i<=Audio::Capacity;++i) {
    in[0]=int16_t(i);
    assert(ring.next(28,1000+i*period,0,true,true,in,out)==(i==Audio::Capacity));
  }
  assert(out[0]==1 && !ring.waiting() && ring.pending()==Audio::Capacity-1);
  ring.clear();
  for (unsigned id=1;id<=500;++id) {
    const uint64_t t0=uint64_t(id)*100000000;
    const unsigned start=id%66;
    const unsigned duration=12+id%84;
    const unsigned latency=1+id%Audio::Lead;
    const uint64_t reply=id%3==0 ? 0 : t0+(14+id%26)*period;
    // A normal call before the optional greeting has no added delay.
    in[0]=777;
    assert(ring.next(id,t0-1,0,false,true,in,out) && out[0]==777);
    ring.start(id,t0);
    unsigned heard=0, last=0;
    for (unsigned i=0;i<350;++i) {
      const uint64_t at=t0+i*period;
      const bool speech=i>=start && i<start+duration;
      const bool vad=speech && i>=start+latency;
      // AFE may flag near-inaudible speech even under the silence threshold.
      const int16_t value=!speech ? 0 : (i==start+10 ? 11 : int(512+i-start));
      std::fill_n(in,Audio::Samples,value);
      const bool ready=ring.next(id,at,reply && at>=reply ? reply : 0,
                                 i>=start+latency,vad,in,out);
      assert(ring.pending()<Audio::Capacity);
      if (at>=t0+Audio::TimeoutMs || (reply && at>=reply+Audio::ReplyMs))
        assert(!ring.waiting());
      if (!ready || !out[0]) continue;
      assert(!ring.waiting());
      if (heard) assert(i==last+1);
      const int expected=heard==10 ? 11 : 512+int(heard);
      for (auto v:out) assert(v==expected);
      ++heard;
      last=i;
    }
    assert(heard==duration && !ring.pending());
    // The microphone can disappear before the reply or the next sender tick.
    ring.start(id,t0);
    in[0]=501;
    assert(!ring.next(id,t0,0,true,true,in,out));
    assert(!ring.next(id,t0+period,0,true,false,nullptr,out));
    assert(!ring.next(id+1,t0+period*2,0,false,false,nullptr,out));
    assert(!ring.pending() && !ring.waiting());
  }
}

int main() {
  duplex_signal();
  capture_cadence();
  opening_audio();
  fixture::backend_pressure();
  fixture::calls();
  fixture::low_memory();
  fixture::openings();
  protocol();
  std::cout<<"PASS: 500 K3 sessions, 500 opening races, live-only hello, stale video and one recovery\n";
}
