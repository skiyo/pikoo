// SPDX-License-Identifier: Apache-2.0
// Synthetic board acceptance. Loopback never uses the network or credentials.
// Only explicit USB preflight uses the configured proxy and Live account.
#include "live_media_check.hpp"
#include "proxy_ice.hpp"
#include "pikoo_live_media.hpp"
#include "pikoo_live_sdp.hpp"
#include "agent_http.hpp"
#include "agent_tunnel.hpp"
#include "wifi_extension.hpp"
#include "mbedtls/platform_util.h"
#include "power_manager.hpp"
#include "esp_h264_enc_single_sw.h"
#include "esp_h264_dec_sw.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_defaults.h"
#include "esp_opus_dec.h"
#include "esp_opus_enc.h"
#include "esp_peer.h"
#include "esp_peer_default.h"
#include "freertos/idf_additions.h"
#include "lwip/sockets.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <ctime>
#include <memory>
#include <new>
#include <string_view>

// Keep these guards on the component side of the socket boundary, including
// ICE connectivity checks. An unexpected candidate must fail closed.
extern "C" int __real_udp_get_local_address(void *, bool, esp_peer_addr_t *);
extern "C" int __real_udp_socket_sendto(void *, esp_peer_addr_t *,
                                        const uint8_t *, int);
constexpr uint8_t loopback[] = {127, 0, 0, 1};
static std::atomic<unsigned> large_rtp{0};
// esp_peer queries the default interface even when ICE has no servers.
// Expose a driverless address to this task only, never change the system's
// default route or start a Wi-Fi interface to satisfy that query.
static thread_local esp_netif_t *local_netif=nullptr;
extern "C" esp_netif_t *__real_esp_netif_get_default_netif();
extern "C" esp_netif_t *__wrap_esp_netif_get_default_netif() {
  return local_netif ? local_netif : __real_esp_netif_get_default_netif();
}
extern "C" int __wrap_udp_get_local_address(void *s, bool v6,
                                            esp_peer_addr_t *address) {
  if (v6 || __real_udp_get_local_address(s, v6, address)) return -1;
  address->family = AF_INET;
  memcpy(address->ipv4, loopback, sizeof(loopback));
  return 0;
}
extern "C" int __wrap_udp_socket_sendto(void *s, esp_peer_addr_t *address,
                                       const uint8_t *data, int length) {
  if (!address || address->family != AF_INET ||
      memcmp(address->ipv4, loopback, sizeof(loopback))) return -1;
  if (length>200 && (data[0]&0xc0)==0x80) ++large_rtp;
  return __real_udp_socket_sendto(s, address, data, length);
}

namespace pikoo::live_media {
namespace {
std::atomic<bool> running{false};
std::atomic<uint64_t> permission{1};
constexpr unsigned internal = MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL;
constexpr unsigned external = MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM;
uint32_t ms() { return esp_timer_get_time()/1000; }

struct Media {
  void *encoder = nullptr, *decoder = nullptr;
  esp_h264_enc_handle_t video = nullptr;
  esp_h264_dec_handle_t verifier = nullptr;
  bool verifier_open=false;
  bool opened = false;
  int16_t tone[320]{}, pcm[1920]{};
  uint8_t opus[1276]{};
  int opus_size = 0;
  static constexpr unsigned pixels = 320*240;
  uint8_t bars[pixels*2], yuv[pixels*3/2], nal[pixels*3/2];
  unsigned nal_size=0, width=0, height=0, peak_us=0;
  void release_video() {
    if (opened) esp_h264_enc_close(video);
    if (video) esp_h264_enc_del(video);
    video = nullptr;
    opened = false;
  }
  ~Media() {
    release_video();
    if (verifier_open) esp_h264_dec_close(verifier);
    if (verifier) esp_h264_dec_del(verifier);
    if (decoder) esp_opus_dec_close(decoder);
    if (encoder) esp_opus_enc_close(encoder);
  }
  // The remote peer here is synthetic. Inspect its decoded Y, U and V
  // planes at the centre of all eight bars, never log an encoded image.
  bool verify(uint8_t *bytes, unsigned size, unsigned index) {
    if (!verifier) {
      esp_h264_dec_cfg_sw_t cfg{};
      cfg.pic_type=ESP_H264_RAW_FMT_I420;
      if (esp_h264_dec_sw_new(&cfg,&verifier) || esp_h264_dec_open(verifier)) return false;
      verifier_open=true;
    }
    esp_h264_dec_in_frame_t in{};
    in.raw_data.buffer=bytes;
    in.raw_data.len=size;
    while (in.raw_data.len) {
      esp_h264_dec_out_frame_t out{};
      in.consume=0;
      int err=esp_h264_dec_process(verifier,&in,&out);
      if (err || !in.consume || in.consume>in.raw_data.len) {
        printf("PIKOO_VIDEO decoder=%d consume=%u remaining=%u\n",err,
               unsigned(in.consume),unsigned(in.raw_data.len));
        return false;
      }
      in.raw_data.buffer+=in.consume;
      in.raw_data.len-=in.consume;
      if (!out.out_size) continue;
      // Some decoders return the coded (macroblock aligned) height. The
      // visible region stays 224x168, but the U/V offsets include padding.
      const unsigned rows=out.out_size*2/(width*3);
      if (!out.outbuf || (rows!=height && rows!=((height+15)&~15u)) ||
          out.out_size!=width*rows*3/2) return false;
      constexpr int bars_yuv[8][3]={{235,128,128},{210,16,146},{169,166,16},
          {144,54,34},{107,202,222},{82,90,240},{41,240,110},{16,128,128}};
      for (unsigned bar=0;bar<8;bar++) {
        unsigned x=(bar*2+1)*width/16;
        unsigned at=width*rows+width*(height/4)/2+x/2;
        unsigned offset[]={width*(height/2)+x,at,at+width*rows/4};
        for (int c=0;c<3;c++)
          if (std::abs(int(out.outbuf[offset[c]])-bars_yuv[(bar+index)%8][c])>15) {
            printf("PIKOO_VIDEO mismatch=%u bar=%u channel=%d rows=%u y=%u\n",
                   index,bar,c,rows,unsigned(out.outbuf[offset[0]]));
            return false;
          }
      }
      return true;
    }
    return false;
  }
  bool audio() {
    esp_opus_enc_config_t e = ESP_OPUS_ENC_CONFIG_DEFAULT();
    e.sample_rate = 16000;
    e.channel = 1;
    e.bitrate = 24000;
    esp_opus_dec_cfg_t d = ESP_OPUS_DEC_CONFIG_DEFAULT();
    d.sample_rate = 16000;
    d.channel = 1;
    d.frame_duration = ESP_OPUS_DEC_FRAME_DURATION_20_MS;
    int input=0, output=0;
    if (esp_opus_enc_open(&e, sizeof(e), &encoder) ||
        esp_opus_dec_open(&d, sizeof(d), &decoder) ||
        esp_opus_enc_get_frame_size(encoder, &input, &output) ||
        input != sizeof(tone) || output <= 0 || output > int(sizeof(opus))) return false;
    for (unsigned i=0; i<320; ++i) tone[i] = i%32 < 16 ? 4000 : -4000;
    esp_audio_enc_in_frame_t in{};
    in.buffer = reinterpret_cast<uint8_t *>(tone);
    in.len = sizeof(tone);
    esp_audio_enc_out_frame_t out{};
    out.buffer = opus;
    out.len = sizeof(opus);
    if (esp_opus_enc_process(encoder, &in, &out) || !out.encoded_bytes ||
        out.encoded_bytes > sizeof(opus)) return false;
    opus_size = out.encoded_bytes;
    return decode(opus, opus_size);
  }
  bool decode(uint8_t *data, unsigned bytes) {
    esp_audio_dec_in_raw_t in{};
    in.buffer=data;
    in.len=bytes;
    esp_audio_dec_out_frame_t out{};
    out.buffer=reinterpret_cast<uint8_t *>(pcm);
    out.len=sizeof(pcm);
    esp_audio_dec_info_t info{};
    if (esp_opus_dec_decode(decoder,&in,&out,&info) || !out.decoded_size ||
        out.decoded_size>sizeof(pcm))
      return false;
    for (unsigned i=0;i<out.decoded_size/sizeof(*pcm);++i)
      if (pcm[i]>200 || pcm[i]<-200) return true;
    return false;
  }
  bool start_video(uint16_t w, uint16_t h) {
    release_video();
    esp_h264_enc_cfg_sw_t cfg{};
    cfg.pic_type=ESP_H264_RAW_FMT_I420;
    cfg.gop=1;
    cfg.fps=1;
    cfg.res={w,h};
    cfg.rc={96000,20,40};
    width=w; height=h;
    if (esp_h264_enc_sw_new(&cfg,&video) || esp_h264_enc_open(video)) return false;
    opened=true;
    return true;
  }
  bool encode(unsigned index) {
    constexpr uint16_t colors[]={0xffff,0xffe0,0x07ff,0x07e0,0xf81f,0xf800,0x001f,0};
    const unsigned n=width*height;
    for (unsigned i=0; i<n; ++i) {
      const auto color=colors[((i%width)*8/width+index)%8];
      bars[i*2]=color>>8;
      bars[i*2+1]=color&255;
    }
    auto t=esp_timer_get_time();
    if (!i420({bars,n*2,width*2,width,height},yuv,sizeof(yuv))) return false;
    esp_h264_enc_in_frame_t in{};
    in.raw_data.buffer=yuv;
    in.raw_data.len=n*3/2;
    in.pts=index*1000;
    esp_h264_enc_out_frame_t out{};
    out.raw_data.buffer=nal;
    out.raw_data.len=sizeof(nal);
    int result=esp_h264_enc_process(video,&in,&out);
    peak_us=std::max(peak_us,unsigned(esp_timer_get_time()-t));
    if (result || !out.length || out.length>sizeof(nal)) return false;
    nal_size=out.length;
    return independent(nal,nal_size);
  }
};

struct Endpoint {
  ~Endpoint() { close(); }
  esp_peer_handle_t handle=nullptr;
  esp_peer_default_cfg_t options{};
  Endpoint *other=nullptr;
  Media *media=nullptr;
  bool caller=false, channel_ready=false;
  std::atomic<bool> channel_open{false}, bad{false};
  bool offer=false, paired=false;
  uint16_t stream=0;
  unsigned audio=0, video=0, events=0, state=0;
  unsigned last_pts=0, frames_seen=0, audible=0;
  bool started=false, acknowledged=false, closed=false, described=false;
  std::string transcript;
  std::string local_offer;
  uint8_t event[4096]{};
  void close() {
    if (handle) esp_peer_close(handle);
    handle=nullptr;
  }
  static int signal(esp_peer_msg_t *msg, void *ctx) {
    auto &e=*static_cast<Endpoint *>(ctx);
    if (msg->type!=ESP_PEER_MSG_TYPE_SDP) return 0;
    if (!msg->data || msg->size<=0 || msg->size>16384 || (e.other && !e.other->handle)) {
      e.bad=true;
      return -1;
    }
    std::string_view sdp(reinterpret_cast<char *>(msg->data), msg->size);
    if (!sdp.empty() && !sdp.back()) sdp.remove_suffix(1);
    const auto shape=inspect(sdp,!e.caller);
    e.offer=shape.media();
    if (e.caller && e.offer) e.local_offer.assign(sdp);
    printf("PIKOO_VIDEO caller=%d opus48=%d h264=%d data=%d udp=%u tcp=%u\n",
           int(e.caller),int(shape.audio),int(shape.h264),int(shape.events),
           shape.udp,shape.passive_tcp);
    if (!e.other) return 0;
    auto result=esp_peer_send_msg(e.other->handle,msg);
    if (result) e.bad=true;
    return result;
  }
  static int changed(esp_peer_state_t state, void *ctx) {
    auto &e=*static_cast<Endpoint *>(ctx);
    e.state=unsigned(state);
    if (state==ESP_PEER_STATE_DATA_CHANNEL_CONNECTED) e.channel_ready=true;
    if (state==ESP_PEER_STATE_CONNECTED) e.paired=true;
    if (state==ESP_PEER_STATE_CONNECT_FAILED || state==ESP_PEER_STATE_DISCONNECTED ||
        state==ESP_PEER_STATE_DATA_CHANNEL_DISCONNECTED) e.bad=true;
    return 0;
  }
  static int channel(esp_peer_data_channel_info_t *info, void *ctx) {
    auto &e=*static_cast<Endpoint *>(ctx);
    if (!info->label || strcmp(info->label,"oai-events")) {
      e.bad=true;
      return -1;
    }
    e.stream=info->stream_id;
    e.channel_open=true;
    return 0;
  }
  static int data(esp_peer_data_frame_t *frame, void *ctx) {
    auto &e=*static_cast<Endpoint *>(ctx);
    if (!e.other) {
      if (!frame->data || frame->size<=0 || frame->size>16384 ||
          frame->type!=ESP_PEER_DATA_CHANNEL_STRING || frame->stream_id!=e.stream) {
        e.bad=true;
        return -1;
      }
      auto message=parse(std::string(reinterpret_cast<char *>(frame->data),frame->size));
      auto type=text(message.get(),"type");
      ++e.events;
      if (type=="session.started") e.started=true;
      if (type=="session.closed") e.closed=true;
      if (type=="session.commentary.appended") e.acknowledged=true;
      if (type=="session.output_transcript.delta" && e.transcript.size()<512) {
        e.transcript+=text(message.get(),"delta").substr(0,128);
        for (const char *word : {"stripe","bars","band","彩条","条纹","色条"})
          if (e.transcript.find(word)!=e.transcript.npos) e.described=true;
      }
      if (type.empty() || type=="error") {
        printf("PIKOO_VIDEO invalid_event=%u\n",e.events);
        e.bad=true;
      }
      return 0;
    }
    if (frame->type!=ESP_PEER_DATA_CHANNEL_STRING || frame->stream_id!=e.stream ||
        frame->size!=sizeof(e.event) || !frame->data ||
        memcmp(e.other->event,frame->data,sizeof(e.event))) e.bad=true;
    else ++e.events;
    return 0;
  }
  static int sound(esp_peer_audio_frame_t *frame, void *ctx) {
    auto &e=*static_cast<Endpoint *>(ctx);
    if (!frame->data || frame->size<=0)
      e.bad=true;
    else if (e.media->decode(frame->data,frame->size)) { ++e.audio; ++e.audible; }
    else if (e.other) e.bad=true;
    return 0;
  }
  static int picture(esp_peer_video_frame_t *frame, void *ctx) {
    auto &e=*static_cast<Endpoint *>(ctx);
    const unsigned t=frame->pts/1000;
    if (e.caller || frame->size<=0 || !independent(frame->data,frame->size) ||
        t<1 || t>7 || t==4 || t<=e.last_pts ||
        !e.media->verify(frame->data,frame->size,t-1)) {
      printf("PIKOO_VIDEO invalid_video bytes=%d pts=%u independent=%d\n",
             int(frame->size),unsigned(frame->pts),int(frame->size>0 &&
             independent(frame->data,frame->size)));
      e.bad=true;
    }
    else { ++e.video; e.last_pts=t; e.frames_seen|=1u<<t; }
    return 0;
  }
  bool open(bool initiator, Endpoint *remote, Media &buffers) {
    caller=initiator; other=remote; media=&buffers;
    memset(event,' ',sizeof(event));
    event[0]='{'; event[1]='}';
    event[2]=caller ? '\t':' ';
    options.agent_recv_timeout=remote ? 1 : 8;
    options.tcp_support=!remote;
    options.max_tcp_connections=1;
    options.data_ch_cfg.send_cache_size=16384;
    options.data_ch_cfg.recv_cache_size=16384;
    options.rtp_cfg.audio_recv_jitter.cache_size=8192;
    options.rtp_cfg.video_recv_jitter.cache_size=64*1024;
    options.rtp_cfg.send_pool_size=64*1024;
    options.rtp_cfg.send_queue_num=64;
    esp_peer_cfg_t cfg{};
    cfg.role=caller ? ESP_PEER_ROLE_CONTROLLING : ESP_PEER_ROLE_CONTROLLED;
    cfg.audio_dir=ESP_PEER_MEDIA_DIR_SEND_RECV;
    cfg.audio_info={ESP_PEER_AUDIO_CODEC_OPUS,48000,2};
    cfg.video_dir=caller ? ESP_PEER_MEDIA_DIR_SEND_ONLY : ESP_PEER_MEDIA_DIR_RECV_ONLY;
    cfg.video_info={ESP_PEER_VIDEO_CODEC_H264, int(media->width), int(media->height), 1};
    cfg.enable_data_channel=true;
    cfg.manual_ch_create=true;
    cfg.no_auto_reconnect=true;
    cfg.extra_cfg=&options;
    cfg.extra_size=sizeof(options);
    cfg.on_msg=signal;
    cfg.on_state=changed;
    cfg.on_channel_open=channel;
    cfg.on_data=data;
    cfg.on_audio_data=sound;
    cfg.on_video_data=picture;
    cfg.on_audio_info=[](esp_peer_audio_stream_info_t *,void *){return 0;};
    cfg.on_video_info=[](esp_peer_video_stream_info_t *,void *){return 0;};
    cfg.ctx=this;
    return !esp_peer_open(&cfg,esp_peer_get_default_impl(),&handle);
  }
  bool send_event() {
    esp_peer_data_frame_t frame{ESP_PEER_DATA_CHANNEL_STRING,stream,event,sizeof(event)};
    return !esp_peer_send_data(handle,&frame);
  }
  bool command(const char *payload) {
    if (strlen(payload)>=sizeof(event)) return false;
    memcpy(event,payload,strlen(payload));
    esp_peer_data_frame_t f{ESP_PEER_DATA_CHANNEL_STRING,stream,event,int(strlen(payload))};
    return !esp_peer_send_data(handle,&f);
  }
  bool send_tone(uint32_t pts) {
    esp_peer_audio_frame_t f{pts,media->opus,media->opus_size};
    return !esp_peer_send_audio(handle,&f);
  }
};

struct Pair {
  Endpoint a, b;
  std::atomic<bool> stop{false}, joined{true};
  esp_netif_t *address=nullptr;
  static void answer(void *arg) {
    auto &pair=*static_cast<Pair *>(arg);
    local_netif=pair.address;
    while (!pair.stop) {
      esp_peer_main_loop(pair.b.handle);
      vTaskDelay(pdMS_TO_TICKS(1));
    }
    local_netif=nullptr;
    pair.joined=true;
    vTaskDeleteWithCaps(nullptr);
  }
  void join() {
    stop=true;
    while (!joined) vTaskDelay(pdMS_TO_TICKS(1));
  }
  ~Pair() {
    join();
    a.close();
    b.close();
    auto netif=local_netif;
    local_netif=nullptr;
    if (netif) esp_netif_destroy(netif);
  }
  const char *run(Media &m) {
    if (esp_netif_init()!=ESP_OK) return "netif";
    esp_netif_ip_info_t ip{};
    ip.ip.addr=htonl(INADDR_LOOPBACK);
    ip.netmask.addr=htonl(0xff000000);
    esp_netif_inherent_config_t base{};
    base.if_key="PIKOO_TEST_LO";
    base.if_desc="test-lo";
    base.ip_info=&ip;
    esp_netif_config_t cfg{};
    cfg.base=&base;
    cfg.stack=ESP_NETIF_NETSTACK_DEFAULT_WIFI_STA;
    local_netif=esp_netif_new(&cfg);
    if (!local_netif) return "local_netif";
    if (!a.open(true,&b,m) || !b.open(false,&a,m)) return "peer";
    if (esp_peer_new_connection(a.handle) || esp_peer_new_connection(b.handle))
      return "offer";
    // DTLS in the Espressif peer can block until its counterpart runs.
    // Two independent loops are required during the handshake. After the
    // channel opens one owner pumps both endpoints and the shared decoder.
    address=local_netif;
    joined=false;
    if (xTaskCreatePinnedToCoreWithCaps(answer,"media-answer",24576,this,3,nullptr,
                                       0,external)!=pdPASS) {
      joined=true;
      return "answer_task";
    }
    bool requested=false;
    char name[]="oai-events";
    esp_peer_data_channel_cfg_t channel{};
    channel.type=ESP_PEER_DATA_CHANNEL_RELIABLE;
    channel.ordered=true;
    channel.label=name;
    auto start=ms();
    while (!a.channel_open || !b.channel_open) {
      if (!permission || a.bad || b.bad || ms()-start > 10000) {
        join();
        return "ice_dtls_sctp";
      }
      if (!requested && a.channel_ready) {
        requested=true;
        if (esp_peer_create_data_channel(a.handle,&channel)) {
          join();
          return "create_channel";
        }
      }
      esp_peer_main_loop(a.handle);
      vTaskDelay(pdMS_TO_TICKS(1));
    }
    join();
    if (!a.paired || !b.paired || !a.offer || !b.offer) return "negotiation";
    if (!a.send_event() || !b.send_event()) return "sctp_send";
    Share share;
    share.begin(1,true);
    uint32_t due=0;
    large_rtp=0;
    unsigned sent=0;
    for (unsigned counter=0; counter<7; ++counter) {
      if (counter==3) share.off();
      if (counter==4 && !share.toggle(1,true)) return "toggle";
      auto ticket=share.permit();
      if ((counter==0 || counter==4) && !share.ready(ticket)) return "permit";
      const auto previous=b.video;
      if (share.sendable(ticket) && !m.encode(counter)) return "keyframe";
      if (share.sendable(ticket)) {
        esp_peer_video_frame_t f{(counter+1)*1000,m.nal,int(m.nal_size)};
        if (esp_peer_send_video(a.handle,&f) || !share.sent(ticket)) return "video_send";
        ++sent;
      }
      auto window=ms();
      due=0;
      while (ms()-window<1000) {
        if (!permission) return "cancelled";
        if (a.bad || b.bad) return "media";
        if (ms()-window>=due) {
          if (!a.send_tone(1000*(counter+1)+due) || !b.send_tone(1000*(counter+1)+due))
            return "opus_send";
          due+=20;
        }
        pump();
      }
      if (counter==3 && b.video!=previous) return "pause";
      printf("PIKOO_VIDEO tx=%u rx=%u pts=%u packets=%u\n",sent,b.video,b.last_pts,large_rtp.load());
    }
    share.end();
    // Initial RTP probation can discard the first packet. Do not forgive
    // any hole after that, especially on resume.
    if ((b.frames_seen & 0xec)!=0xec || b.last_pts!=7) return "video_receive";
    if (!a.audio || !b.audio) return "opus_receive";
    if (a.events!=1 || b.events!=1) return "sctp_receive";
    return "ok";
  }
  void pump() {
    esp_peer_main_loop(a.handle);
    esp_peer_main_loop(b.handle);
    vTaskDelay(pdMS_TO_TICKS(1));
  }
};

const char *exercise(std::string &offer) {
  for (const char *tag : {"AGENT","PEER_DEF","DTLS","SCTP","SDP","ICE"})
    esp_log_level_set(tag,ESP_LOG_NONE);
  void *data=heap_caps_malloc(sizeof(Media),external);
  if (!data) return "psram";
  auto destroy=[](Media *m){m->~Media(); heap_caps_free(m);};
  std::unique_ptr<Media,decltype(destroy)> m(new(data) Media,destroy);
  if (!m->audio()) return "opus";
  for (unsigned w : {320u,224u}) {
    if (!m->start_video(w,w*3/4)) return "h264_open";
    for (unsigned i=0; i<3; ++i)
      if (!m->encode(i)) return "h264_encode";
    printf("PIKOO_VIDEO width=%u encoded=%u max_us=%u internal=%u psram=%u\n",
           w,m->nal_size,m->peak_us,unsigned(heap_caps_get_free_size(internal)),
           unsigned(heap_caps_get_free_size(external)));
    m->peak_us=0;
  }
  auto peers=std::unique_ptr<Pair>(new(std::nothrow) Pair);
  if (!peers) return "peer_memory";
  auto result=peers->run(*m);
  auto &a=peers->a, &b=peers->b;
  if (a.offer) offer=std::move(a.local_offer);
  printf("PIKOO_VIDEO states=%u,%u sdp=%d,%d events=%u,%u opus=%u,%u video=%u,%u internal=%u psram=%u stack=%u\n",
         a.state,b.state,int(a.offer),int(b.offer),a.events,b.events,a.audio,b.audio,a.video,b.video,
         unsigned(heap_caps_get_free_size(internal)),unsigned(heap_caps_get_free_size(external)),
         unsigned(uxTaskGetStackHighWaterMark(nullptr)));
  return result;
}

// The link check is separate from preflight. Only the USB operator can
// activate a ticket. It uses the actual peer offer, not the loopback offer.
struct Link {
  IcePipe pipe;
  Endpoint endpoint;
  bool offer(Media &media) {
    pipe.select();
    if (!endpoint.open(true,nullptr,media) || esp_peer_new_connection(endpoint.handle)) return false;
    const auto begin=ms();
    while (!endpoint.offer && !endpoint.bad && ms()-begin<2500) {
      esp_peer_main_loop(endpoint.handle);
      vTaskDelay(pdMS_TO_TICKS(1));
    }
    return endpoint.offer && pipe.attached && !endpoint.bad;
  }
  const char *exchange(std::string &sdp) {
    auto &e=endpoint;
    esp_peer_msg_t answer{ESP_PEER_MSG_TYPE_SDP,reinterpret_cast<uint8_t *>(sdp.data()),
                          int(sdp.size())};
    if (esp_peer_send_msg(e.handle,&answer)) return "answer";
    const auto begin=ms();
    bool requested=false;
    char label[]="oai-events";
    esp_peer_data_channel_cfg_t ch{};
    ch.type=ESP_PEER_DATA_CHANNEL_RELIABLE;
    ch.ordered=true;
    ch.label=label;
    while (!e.started || !e.channel_open) {
      if (!permission || e.bad || pipe.failed || ms()-begin>=12000) return "ice_or_channel";
      if (!requested && e.channel_ready) {
        requested=true;
        if (esp_peer_create_data_channel(e.handle,&ch)) return "channel";
      }
      esp_peer_main_loop(e.handle);
      vTaskDelay(pdMS_TO_TICKS(1));
    }
    if (!e.paired || !pipe.received || !pipe.sent) return "pair";
    const auto started=ms();
    uint32_t sound=0, picture=0;
    unsigned audio_tx=0, video_tx=0;
    bool asked=false;
    Share share;
    share.begin(1,true);
    auto permit=share.permit();
    share.ready(permit);
    while (permission && !e.bad && !pipe.failed && ms()-started<8500) {
      const unsigned elapsed=ms()-started;
      if (elapsed>=sound && elapsed<800) {
        if (!e.send_tone(elapsed+1000)) break;
        ++audio_tx;
        sound+=20;
      }
      if (elapsed>=picture && video_tx<3) {
        if (!share.sendable(permit)) break;
        esp_peer_video_frame_t frame{1000+elapsed,e.media->nal,int(e.media->nal_size)};
        if (esp_peer_send_video(e.handle,&frame)) break;
        share.sent(permit);
        ++video_tx;
        picture+=1000;
        if (video_tx==3) share.off();
      }
      if (elapsed>=2300 && !asked) {
        asked=true;
        if (!e.command(R"({"type":"session.commentary.append","event_id":"lab01","delegation_id":null,"content":"Briefly describe the pattern and colors in the shared video in English. If there is no image, say so."})")) break;
      }
      if (elapsed>5500 && e.acknowledged && e.audible && e.described) break;
      esp_peer_main_loop(e.handle);
      vTaskDelay(pdMS_TO_TICKS(1));
    }
    share.end();
    if (e.channel_open && !pipe.failed && !e.closed &&
        e.command(R"({"type":"session.close"})")) {
      auto closing=ms();
      while (!e.closed && !e.bad && !pipe.failed && ms()-closing<15000) {
        esp_peer_main_loop(e.handle);
        vTaskDelay(pdMS_TO_TICKS(1));
      }
      printf("PIKOO_VIDEO close_ms=%u bad=%d\n",unsigned(ms()-closing),int(e.bad));
    }
    printf("PIKOO_VIDEO started_ms=%u audio_tx=%u video_tx=%u audible=%u ack=%d pattern=%d closed=%d\n",
           unsigned(started-begin),audio_tx,video_tx,e.audible,int(e.acknowledged),
           int(e.described),int(e.closed));
    if (!audio_tx || video_tx!=3 || !e.audible || !e.acknowledged || !e.closed) return "partial";
    return e.described ? "synthetic_ok" : "video_unconfirmed";
  }
  const char *run(esp_transport_handle_t tunnel,std::string &sdp,Target target) {
    auto filtered=selected_answer(sdp,target);
    if (filtered.empty() || !pipe.pin(tunnel,target)) return "pin";
    printf("PIKOO_VIDEO setup_actpass=%d response_active=%d passive=%d lite=%d\n",
           int(endpoint.local_offer.find("a=setup:actpass")!=std::string::npos),
           int(sdp.find("a=setup:active")!=std::string::npos),
           int(sdp.find("a=setup:passive")!=std::string::npos),
           int(sdp.find("a=ice-lite")!=std::string::npos));
    auto begin=ms();
    const char *result=exchange(filtered);
    printf("PIKOO_VIDEO ice_ms=%u active=%d passive=%d connects=%u attempts=%u reads=%u bytes=%u error=%d\n",
           unsigned(ms()-begin),int(endpoint.local_offer.find("tcptype active")!=std::string::npos),
           int(endpoint.local_offer.find("tcptype passive")!=std::string::npos),
           pipe.connects.load(),pipe.attempts.load(),pipe.reads.load(),pipe.input_bytes.load(),
           pipe.error.load());
    printf("PIKOO_VIDEO rtc_state=%u tx=%u rx=%u refused=%u failed=%d events=%u internal=%u stack=%u\n",
           endpoint.state,pipe.sent.load(),pipe.received.load(),pipe.refused.load(),
           int(pipe.failed.load()),endpoint.events,unsigned(heap_caps_get_free_size(internal)),
           unsigned(uxTaskGetStackHighWaterMark(nullptr)));
    endpoint.close();
    mbedtls_platform_zeroize(filtered.data(),filtered.size());
    return result;
  }
};

const char *probe(const AgentConfig &config, const std::string &local,bool activate) {
  const auto start=ms();
  while (!wifi::connected() || time(nullptr)<1700000000) {
    if (!permission) return "cancelled";
    // The regular session task sleeps in muted standby. Run the station
    // state machine here too. It uses a try-lock shared with normal polling.
    wifi::poll(uint64_t(esp_timer_get_time()/1000));
    if (ms()-start>=20000) return wifi::connected() ? "clock" : "wifi";
    vTaskDelay(pdMS_TO_TICKS(50));
  }
  auto destroy=[](Media *m){m->~Media(); heap_caps_free(m);};
  std::unique_ptr<Media,decltype(destroy)> media(nullptr,destroy);
  std::unique_ptr<Link> link;
  if (activate) {
    auto mem=heap_caps_malloc(sizeof(Media),external);
    if (!mem) return "psram";
    media.reset(new(mem) Media);
    if (!media->audio() || !media->start_video(224,168) || !media->encode(0)) return "encode";
    link.reset(new(std::nothrow) Link);
    if (!link || !link->offer(*media)) return "link_offer";
  }
  const auto offer=activate ? active_offer(link->endpoint.local_offer) : local;
  const int upgrade=activate ? -1 : udp_upgrade_status(config.network);
  if (!activate) {
    printf("PIKOO_VIDEO udp_upgrade=%d\n",upgrade);
    // Same authority, CONNECT implementation, no payload and same deadline
    // as the ICE test. Distinguish a transport timeout from early EOF.
    auto control=ice_tunnel(config.network);
    if (!control) return "control_transport";
    const bool connected=esp_transport_connect(control,"api.openai.com",443,6500)==0;
    char one;
    auto opened=ms();
    int idle=connected ? esp_transport_read(control,&one,1,1800) : -1;
    printf("PIKOO_VIDEO control_connect=%d idle_read=%d idle_ms=%u\n",
           tunnel_status(control),idle,unsigned(ms()-opened));
    esp_transport_destroy(control);
  } else printf("PIKOO_VIDEO offered_active=%u\n",inspect(offer,false).active_tcp);
  if (offer.empty() || !inspect(offer,false).media()) return "local_offer";
  const auto &live=config.live;
  if ((live.url!="wss://api.openai.com/v1/live/sessions" &&
       live.url!="wss://api.openai.com/v1/live") ||
      live.api_key.empty() || live.model!="gpt-live-1.2")
    return "not_official_live12";
  auto root=parse(R"({"session":{"model":"gpt-live-1.2","audio":{"output":{"voice":"marin"}},"store":false,"delegation":{"type":"client"}},"transport":{"type":"webrtc"}})");
  if (!root || !cJSON_AddStringToObject(cJSON_GetObjectItemCaseSensitive(root.get(),"transport"),
                                        "sdp",offer.c_str())) return "request_memory";
  HttpRequest req;
  req.url="https://api.openai.com/v1/live/connections";
  req.scope=req.token=1;
  req.retry_transport=false;
  req.deadline=uint64_t(esp_timer_get_time()/1000)+15000;
  req.body=json(root.get());
  if (req.body.empty()) return "request_memory";
  req.authorization=live.authorization();
  if (!permission) return "cancelled";
  HttpClient client;
  auto res=client.request(req,config.network,permission,permission);
  mbedtls_platform_zeroize(req.authorization.data(),req.authorization.size());
  mbedtls_platform_zeroize(req.body.data(),req.body.size());
  client.close();
  printf("PIKOO_VIDEO ticket_http=%d elapsed_ms=%u\n",res.status,unsigned(ms()-start));
  if (res.status!=201) return "ticket_http";
  auto answer=parse(res.body);
  mbedtls_platform_zeroize(res.body.data(),res.body.size());
  auto transport=field(answer.get(),"transport");
  if (!transport || text(transport,"type")!="webrtc") return "ticket_shape";
  auto sdp=text(transport,"sdp");
  Target target;
  auto caps=inspect(sdp,true,&target);

  printf("PIKOO_VIDEO accepted_opus=%d h264=%d data=%d udp=%u passive_tcp=%u\n",
         int(caps.audio),int(caps.h264),int(caps.events),caps.udp,caps.passive_tcp);
  if (!caps.media()) return "media_rejected";
  if (target.port && permission) {
    Target alternate;
    inspect(sdp,true,&alternate,target.address);
    const char *result="tcp_proxy_failed";
    for (auto endpoint : {target,alternate}) {
      if (!endpoint.port || !permission) break;
      auto tunnel=ice_tunnel(config.network);
      if (!tunnel) return "ice_transport";
      const std::string host(endpoint.address);
      const bool connected=esp_transport_connect(tunnel,host.c_str(),endpoint.port,6500)==0;
      // A proxy may acknowledge CONNECT before its upstream dial finishes.
      // No ICE or DTLS bytes have been sent. A passive candidate cannot
      // legitimately initiate an RFC 4571 stream on an inactive ticket.
      const auto opened=ms();
      char one;
      const int early=connected ? esp_transport_read(tunnel,&one,1,1800) : -1;
      printf("PIKOO_VIDEO ice_connect=%d alternate=%d idle_read=%d idle_ms=%u\n",
             tunnel_status(tunnel),int(bool(alternate.port)),early,unsigned(ms()-opened));
      const bool ready=connected && !early;
      if (connected) result=ready ? "tcp_connected" : "closed_before_ice";
      if (link && ready && permission) result=link->run(tunnel,sdp,endpoint);
      esp_transport_destroy(tunnel);
      if (ready) break; // Never send a second check after possible activation.
    }
    mbedtls_platform_zeroize(sdp.data(),sdp.size());
    return result;
  }
  if (caps.passive_tcp) return "no_approved_tcp";
  if (caps.udp && upgrade==101) return "udp_needs_validation";
  return caps.udp ? "no_approved_udp" : "no_candidates";
}

struct Request {
  PowerManager *power;
  const AgentConfig *config;
  Radio radio;
  bool activate;
};
void worker(void *arg) {
  {
    std::unique_ptr<Request> req(static_cast<Request *>(arg));
    PowerManager::Lease lease(*req->power,PowerManager::Usb);
    auto before=heap_caps_get_free_size(internal);
    std::string offer;
    auto result=exercise(offer);
    printf("PIKOO_VIDEO result=%s route=loopback internal_before=%u internal_after=%u psram_after=%u\n",
           result,unsigned(before),unsigned(heap_caps_get_free_size(internal)),
           unsigned(heap_caps_get_free_size(external)));
    if (req->config && req->radio && permission && (!req->activate || !strcmp(result,"ok"))) {
      const char *report="no_approved_proxy";
      if (!req->config->network.proxy_url.empty()) {
        report=req->radio(true) ? probe(*req->config,offer,req->activate) : "radio_unavailable";
        if (!req->radio(false)) report="radio_shutdown";
      }
      printf("PIKOO_VIDEO preflight=%s\n",report);
    }
    mbedtls_platform_zeroize(offer.data(),offer.size());
  }
  running=false;
  vTaskDeleteWithCaps(nullptr);
}
} // namespace

bool busy() { return running.load(); }
void cancel() { permission=0; }
void check(PowerManager &power, const AgentConfig *config, Radio radio,bool activate) {
  if (running.exchange(true)) { printf("PIKOO_VIDEO busy\n"); return; }
  permission=1;
  auto req=new(std::nothrow) Request{&power,config,radio,activate};
  if (!req || xTaskCreatePinnedToCoreWithCaps(worker,"media-check",32768,req,3,nullptr,
                                     1,external)!=pdPASS) {
    delete req;
    running=false;
    printf("PIKOO_VIDEO result=task\n");
  }
}
} // namespace pikoo::live_media
