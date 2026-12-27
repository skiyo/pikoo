// SPDX-License-Identifier: Apache-2.0
#include "pikoo_live_media.hpp"
#include "../platform/esp32/main/live_card.hpp"
#include "../platform/esp32/main/live_fault.hpp"
#include "pikoo_video_workspace.hpp"
#include "pikoo_sctp_receipts.hpp"
#include "pikoo_live_sdp.hpp"
#include "pikoo_ice_packet.hpp"
#include "pikoo_pcmu.hpp"
#include "pikoo_rtcp_reports.hpp"
#include "../platform/esp32/main/video_output.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <vector>

using namespace pikoo::live_media;

struct FaultStorage {
  inline static int fail, requests, live;
  static uint8_t *allocate(size_t n) {
    if (++requests == fail) return nullptr;
    ++live;
    return new uint8_t[n];
  }
  static void release(uint8_t *p, size_t n) {
    assert(n && live > 0);
    --live;
    delete[] p;
  }
};
static void workspace() {
  static_assert(VideoLayout::for_size(128,96).bytes() == 126464);
  static_assert(VideoLayout::for_size(320,240).bytes() == 384000);
  for (int fail : {1,2,3}) {
    VideoWorkspace<FaultStorage> w;
    FaultStorage::requests = 0;
    FaultStorage::fail = fail;
    assert(!w.prepare(0xffffffffu,96) && !w.prepare(128,240));
    assert(!FaultStorage::requests && !w.prepare(128,96));
    assert(!w.bars && !w.yuv && !w.nal && !FaultStorage::live);
    assert(w.prepare(128,96) && w.capacity.rgb == 75264);
    std::fill_n(w.bars, w.capacity.rgb, 0xff);
    assert(reduce_for_call(w.bars, w.capacity.rgb));
    assert(i420({w.bars,128*96*2,256,128,96},w.yuv,w.capacity.yuv));
    assert(w.prepare(224,168) && FaultStorage::live == 3);
    assert(w.prepare(320,240) && FaultStorage::live == 3);
  }
  assert(!FaultStorage::live);
}

static void raster(unsigned w, unsigned h) {
  const auto stride=w*2+8;
  const auto n=w*h;
  std::vector<uint8_t> in(stride*h,0xaa), out(n*3/2+1,0xba);
  Preview image{in.data(),in.size(),stride,w,h};
  for (unsigned y=0;y<h;++y) {
    for (unsigned x=0;x<w;++x) {
      const unsigned pixel=(x<w/2 ? (y<h/2?0xf800:0x001f) : (y<h/2?0x07e0:0xffff));
      in[y*stride+2*x]=pixel>>8;
      in[y*stride+2*x+1]=pixel&255;
    }
  }
  assert(!i420(image,out.data(),out.size()-2));
  assert(i420(image,out.data(),out.size()-1));
  const auto u=out.data()+n, v=u+n/4;
  assert(out.front()==82 && out[w-1]==144 && out[n-w]==41 && out[n-1]==235);
  assert(u[0]==90 && v[0]==240 && u[w/2-1]==54 && v[w/2-1]==34);
  assert(u[n/4-w/2]==240 && v[n/4-w/2]==110);
  assert(u[n/4-1]==128 && v[n/4-1]==128 && out.back()==0xba);
  --image.bytes;
  assert(!i420(image,out.data(),out.size()));
  image.stride=SIZE_MAX;
  assert(!i420(image,out.data(),out.size()));
  image.width=1024;
  image.height=768;
  assert(!i420(image,out.data(),out.size()));
}

static void receipts() {
  using R=SctpReceipts;
  R rx;
  uint8_t packet[36]{}, ack[R::size]{};
  R::put(packet,0x12345678);
  R::put(packet+12,0x01000014);
  R::put(packet+16,0x345);
  rx.sent(packet,32);
  R::put(packet,0x56781234);
  R::put(packet+4,0x345);
  R::put(packet+12,0x02000014);
  R::put(packet+16,0x567);
  R::put(packet+28,0xfffffffe);
  R::put(packet+8,R::checksum(packet,32));
  rx.received(packet,32);
  R::put(packet,0x12345678);
  R::put(packet+4,0x567);
  R::put(packet+12,0x0a000004);
  rx.sent(packet,16);
  R::put(packet,0x56781234);
  R::put(packet+4,0x345);
  auto message=[&](uint32_t seq,uint32_t flags,uint32_t protocol=51) {
    R::put(packet+12,(flags<<16)|20);
    R::put(packet+16,seq);
    R::put(packet+20,0x00010000);
    R::put(packet+24,protocol);
    R::put(packet+8,R::checksum(packet,32));
    rx.received(packet,32);
  };
  message(0xfffffffe,3,50);
  assert(!rx.ack(ack));
  rx.delivered(1,false);
  assert(rx.ack(ack) && R::get(ack+16)==0xfffffffe && R::get(ack)==0x12345678);
  assert(R::get(ack+4)==0x567 && R::get(ack+8)==R::checksum(ack,sizeof(ack)));
  assert(!rx.ack(ack));
  message(0,1);
  rx.delivered(1,true);
  assert(!rx.ack(ack)); // missing first fragment
  message(0xffffffff,2);
  rx.delivered(1,true);
  // The first fragment must advance the transport window even if the
  // sender refuses to send the last fragment before receiving this SACK.
  assert(rx.ack(ack) && R::get(ack+16)==0xffffffff);
  message(0xffffffff,2);
  assert(rx.ack(ack) && R::get(ack+16)==0xffffffff);
  message(0,1);
  rx.delivered(2,true);
  assert(!rx.ack(ack)); // another stream
  rx.delivered(1,true);
  assert(rx.ack(ack) && !R::get(ack+16));
  message(0,1);
  assert(rx.ack(ack) && !R::get(ack+16)); // repeat receipt on retransmission
  packet[28]^=1;
  rx.received(packet,32);
  assert(!rx.ack(ack) && rx.invalid==1);
  uint8_t bundled[52]{};
  message(1,3);
  std::copy(packet,packet+32,bundled);
  std::copy(packet+12,packet+32,bundled+32);
  R::put(bundled+36,2);
  R::put(bundled+8,R::checksum(bundled,sizeof(bundled)));
  rx.received(bundled,sizeof(bundled));
  rx.delivered(1,true);
  assert(rx.ack(ack) && R::get(ack+16)==1);
  rx.delivered(1,true);
  assert(rx.ack(ack) && R::get(ack+16)==2);
  message(3,3);
  rx.delivered(1,true);
  rx.sent(ack,sizeof(ack));
  assert(!rx.ack(ack)); // native peer took over
}

static void reception() {
  AudioReports reports;
  const uint8_t sent[]={128,0,0,2,0,0,0,0,1,2,3,4};
  uint8_t packet[]={128,202,0,0, 130,201,0,13,0,0,0,1,
      5,6,7,8,0,0,0,99,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
      1,2,3,4,247,0,0,236,0,0,255,254,0,0,0,160,0,0,0,0,0,0,0,0};
  std::vector<AudioReports::Sample> rows;
  auto accept=[&](AudioReports::Sample s){rows.push_back(s);};
  reports.read(packet,sizeof packet,accept);
  reports.sent(sent,11);
  reports.read(packet,sizeof packet,accept);
  reports.sent(sent,sizeof sent);
  for (size_t n=0;n<sizeof packet;++n) reports.read(packet,n,accept);
  assert(rows.empty());
  reports.read(packet,sizeof packet,accept);
  assert(rows.size()==1 && rows[0].loss==236 && rows[0].fraction==247);
  assert(rows[0].behind==4 && rows[0].jitter==160);
  packet[4]=131;
  reports.read(packet,sizeof packet,accept); // impossible block count
  packet[4]=162;
  reports.read(packet,sizeof packet,accept); // invalid padding
  assert(rows.size()==1);
  packet[4]=129;
  packet[5]=200;
  packet[32]=1;packet[33]=2;packet[34]=3;packet[35]=4; // SR, 28 byte header
  packet[37]=255;
  reports.read(packet,sizeof packet,accept);
  assert(rows.size()==2 && !rows[1].loss);
}

static void video_reports() {
  VideoReports video;
  VideoMetrics m;
  uint8_t tx[12]={128,102,255,254,0,0,0,11,1,2,3,4};
  uint8_t rr[32]={129,201,0,7,0,0,0,1,1,2,3,4,0,0,0,0,0,0,255,255};
  video.read(rr,sizeof rr,m);
  assert(!m.reports);
  video.sent(tx,1310,m);
  tx[3]=255; tx[1]|=128;
  video.sent(tx,200,m);
  video.sent(tx,200,m);
  assert(m.markers==1 && m.multi==1 && m.packets==2 && m.repeated==1 &&
         m.over==1 && m.largest==1310 && !m.gaps && !m.reports);
  tx[2]=tx[3]=0; ++tx[7];
  video.sent(tx,64,m);
  assert(!m.gaps && m.markers==2 && m.multi==1);
  for (unsigned n=0;n<sizeof rr;++n) video.read(rr,n,m);
  rr[11]=9; // another SSRC
  video.read(rr,sizeof rr,m);
  assert(!m.reports && !m.covered);
  rr[11]=4;
  rr[12]=64; rr[15]=1;
  video.read(rr,sizeof rr,m);
  assert(m.covered==1 && m.through==2 && m.reports==1 && m.peak_loss==1 && m.fraction==64);
  rr[12]=rr[15]=0; rr[17]=1; rr[18]=rr[19]=0;
  video.read(rr,sizeof rr,m);
  assert(m.covered==2 && m.through==3 && m.reports==2 && m.peak_loss==1 && !m.loss);
  rr[19]=2; // not yet sent
  video.read(rr,sizeof rr,m);
  rr[18]=rr[19]=255; // stale
  video.read(rr,sizeof rr,m);
  assert(m.reports==2 && m.through==3);
  const uint8_t compound[]={129,205,0,3,0,0,0,0,1,2,3,4,0,1,0,2,
                            129,206,0,2,0,0,0,0,1,2,3,4};
  video.read(compound,sizeof compound,m);
  assert(m.nack==1 && m.pli==1);
  tx[1]=0; video.sent(tx,12,m); // PCMU
  tx[1]=201; video.sent(tx,32,m); // RTCP, not media
  assert(m.packets==3);
  tx[1]=230;
  for (unsigned i=1;i<=80;++i) {
    tx[3]=i; ++tx[7];
    video.sent(tx,12,m);
  }
  rr[18]=0; rr[19]=76;
  video.read(rr,sizeof rr,m);
  assert(m.markers==82 && m.covered==78 && m.through==79);
  rr[17]=0; rr[19]=80;  // same low bits, previous cycle
  video.read(rr,sizeof rr,m);
  assert(m.covered==78 && m.through==79);
  ++tx[11]; // new video source, independent counters
  video.sent(tx,55,m);
  video.read(rr,sizeof rr,m);
  assert(!m.reports && m.packets==1 && !m.peak_loss && !m.covered);
}

static void media_headroom() {
  std::array<uint8_t,VideoOutput::Limit> bytes{};
  VideoOutput output;
  unsigned seen=0;
  output.context=&seen;
  output.deliver=[](uint8_t *p,size_t n,void *ctx) {
    assert(p[0]==128 && p[1]==230 && p[3]==44 && p[11]==7);
    assert(n==1172 && p[12]==28 && p[13]==0x85);
    for (size_t i=14;i<n;++i) assert(p[i]==uint8_t(i));
    ++*static_cast<unsigned *>(ctx);
  };
  bytes[0]=128; bytes[1]=230; bytes[3]=44; bytes[11]=7;
  auto *p=bytes.data()+VideoOutput::Reserve;
  p[12]=28; p[13]=0x85;
  for (size_t i=14;i<bytes.size()-VideoOutput::Reserve;++i) p[i]=uint8_t(i);
  VideoOutput::forward(bytes.data(),bytes.size(),&output);
  assert(!output.invalid && output.packets==1 && output.fragments==1 && output.markers==1 && seen==1);
  assert(bytes[0]==128 && bytes[11]==7);
  for (size_t n=0;n<=VideoOutput::Reserve+14u;++n) {
    output.invalid=false;
    VideoOutput::forward(bytes.data(),n,&output);
    assert(output.invalid && seen==1);
  }
  for (unsigned bad:{0u,129u,144u,160u}) {
    output.invalid=false;
    bytes[0]=bad;
    VideoOutput::forward(bytes.data(),bytes.size(),&output);
    assert(output.invalid && seen==1);
  }
}

static void voice_packets() {
  PacketWriter writer;
  Pcmu encoder, reference;
  std::array<uint8_t,320> bytes{}, expected{};
  std::array<int16_t,640> pcm{};
  std::vector<uint8_t> sent;
  unsigned calls=0;
  auto save=[&](uint8_t *p,int n) {
    sent.insert(sent.end(),p,p+n);
    ++calls;
    return n;
  };
  for (uint32_t i=0;i<500;++i) {
    sent.clear();
    const auto start=UINT32_MAX-49+40*i;
    for (unsigned j=0;j<pcm.size();++j)
      pcm[j]=i%4 ? int16_t((i+j*997)%61440-30720) : 0;
    assert(encoder.pack(pcm.data(),640,bytes.data(),320));
    unsigned packet=0;
    auto send=[&](uint32_t pts,uint8_t *data,int n) {
      assert(n==160 && pts==start+20*packet);
      assert(reference.pack(pcm.data()+packet*320,320,expected.data(),160));
      assert(!memcmp(data,expected.data(),160));
      uint8_t mock[182]={0x80,0};
      memcpy(mock+12,data,160);
      ++packet;
      return writer.frame(mock,sizeof mock,true,save);
    };
    auto next=start;
    assert(Pcmu::send_pair(next,bytes.data(),320,send));
    assert(next==uint32_t(start+40));
    assert(writer.flush(save) && packet==2 && calls==i+1 && sent.size()==368);
    for (unsigned j=0;j<2;++j) {
      auto *wire=sent.data()+j*184;
      assert(!wire[0] && wire[1]==182 && !memcmp(wire+14,bytes.data()+j*160,160));
    }
  }
  auto stop=[&](uint32_t,uint8_t *,int) { ++calls;return false; };
  uint32_t next=0;
  assert(!Pcmu::send_pair(next,nullptr,320,stop));
  assert(!Pcmu::send_pair(next,bytes.data(),319,stop));
  assert(!Pcmu::send_pair(next,bytes.data(),320,stop) && calls==501 && !next);
  // Interrupt between the two submissions while crossing the clock wrap.
  // The first packet was numbered but still held; no bytes may leak.
  next=UINT32_MAX-12;
  sent.clear();
  assert(!Pcmu::send_pair(next,bytes.data(),320,[&](uint32_t at,uint8_t *p,int) {
    if (p!=bytes.data()) return false;
    assert(at==UINT32_MAX-12);
    uint8_t pending[182]={0x80,0};
    return writer.frame(pending,sizeof pending,true,save);
  }));
  writer.discard();
  assert(sent.empty() && next==7);
  unsigned quiet=0;
  assert(Pcmu::send_pair(next,bytes.data(),320,[&](uint32_t at,uint8_t *,int) {
    assert(at==7+20*quiet++);
    return true;
  }));
  assert(quiet==2 && next==47);
  // A cancelled first half cannot become part of the next tick. Non-audio
  // traffic stays in order and never waits for a second packet.
  uint8_t voice[182]={0x80,0x80};
  uint8_t control[16]={0x80,201};
  sent.clear();
  assert(writer.frame(voice,sizeof voice,true,save) && sent.empty());
  writer.discard();
  assert(writer.frame(control,sizeof control,true,save) && sent.size()==18);
  assert(writer.frame(voice,sizeof voice,true,save) && sent.size()==18);
  assert(writer.frame(control,sizeof control,true,save) && sent.size()==220);
  sent.clear();
  assert(writer.frame(voice,sizeof voice,true,save));
  std::array<uint8_t,PacketReader::limit> big{};
  assert(writer.frame(big.data(),big.size(),false,save));
  assert(sent.size()==184+2+big.size());
  sent.clear();
  assert(writer.frame(voice,sizeof voice,true,save));
  assert(writer.flush([&](uint8_t *p,int n) {return save(p,std::min(n,7));}));
  assert(sent.size()==184 && !memcmp(sent.data()+2,voice,sizeof voice));
  for (int bad : {-1,0,400}) {
    PacketWriter broken;
    unsigned tries=0;
    assert(broken.frame(voice,sizeof voice,true,save));
    assert(!broken.frame(voice,sizeof voice,true,
        [&](uint8_t *,int){return ++tries==1 ? 11 : bad;}));
    assert(tries==2 && !broken.flush(save));
    assert(!broken.frame(voice,sizeof voice,false,save));
  }
}

static void blocked_proxy() {
  uint8_t frame[184]{};
  uint32_t clock=0;
  auto now=[&]{return clock;};
  bool allowed=true;
  auto permit=[&]{return allowed;};
  unsigned waits=0;
  for (unsigned stalls : {0,1,2,4,5,7,8,13,23,24}) {
    const auto start=clock=UINT32_MAX-80;
    unsigned calls=0;
    int consumed=0;
    const int n=write_stream(frame,sizeof frame,start,now,permit,
        [&](uint8_t *p,int size,unsigned slice) {
          assert(p==frame+consumed && size==int(sizeof frame)-consumed);
          assert(slice>0 && slice<=25);
          if (!calls++) {
            consumed+=11;
            return 11;
          }
          if (calls<=stalls+1) {
            clock+=slice;
            return 0;
          }
          consumed+=size;
          return size;
        },waits);
    assert(waits==stalls && clock-start==25*stalls);
    if (stalls==24) assert(n==-ETIMEDOUT && consumed==11);
    else assert(n==int(sizeof frame) && consumed==n);
  }
  for (int error : {-3,201}) {
    unsigned calls=0;
    assert(write_stream(frame,sizeof frame,clock,now,permit,
        [&](uint8_t*,int,unsigned) {++calls;return error;},waits)==(error<0?error:-EIO));
    assert(calls==1 && !waits);
  }
  assert(write_stream(frame,sizeof frame,clock,now,permit,
      [](uint8_t*,int,unsigned){return 0;},waits)==-ETIMEDOUT && waits==24);
  assert(write_stream(frame,sizeof frame,clock,now,permit,
      [&](uint8_t*,int,unsigned slice) {
        assert(slice==(waits ? 2u : 25u));
        clock+=waits ? 2 : 598;
        return 0;
      },waits)==-ETIMEDOUT && waits==2);
  assert(write_stream(frame,sizeof frame,clock,now,permit,
      [&](uint8_t*,int,unsigned) {allowed=false;return 0;},waits)==-ECANCELED && waits==1);
  allowed=true;
  assert(write_stream(frame,sizeof frame,clock,now,permit,
      [&](uint8_t*,int,unsigned) {assert(allowed);allowed=false;return 5;},waits)==-ECANCELED && !waits);
}

static void test_cards() {
  for (unsigned width : {224u,320u}) {
    const unsigned height=width*3/4;
    std::vector<uint8_t> raw(width*height*2+8,0xab),small(128*96*2),i420buf(128*96*3/2);
    const char *colors[]={"RED","Blue","green","yellow"};
    const uint16_t centers[]={0xf800,0x001f,0x07e0,0xffe0};
    const char *shapes[]={"circle","SQUARE","triangle"};
    for (unsigned idx=0;idx<12;++idx) {
      TestCard card{width,idx};
      assert(!card.draw(nullptr,raw.size()) && !card.draw(raw.data(),raw.size()-9));
      assert(card.draw(raw.data(),raw.size()-8));
      assert(raw[raw.size()-8]==0xab && raw[0]==0xff && raw[1]==0xff);
      if (width==224) reduce_rgb565<224>(raw.data(),small.data());
      else reduce_rgb565<320>(raw.data(),small.data());
      const auto at=2*(128*48+64);
      assert((small[at]*256+small[at+1])==centers[idx/3]);
      assert(i420({small.data(),small.size(),256,128,96},i420buf.data(),i420buf.size()));
      assert(i420buf[0]!=i420buf[at/2]);
      for (unsigned other=0;other<12;++other) {
        const auto guess=std::string(colors[other/3])+" "+shapes[other%3]+".";
        assert(card.matches(guess)==(other==idx));
        assert(!card.matches("Not "+guess));
      }
      assert(!card.matches("a blue circle or a red square"));
      assert(!card.matches("unknown") && !card.matches("infrared square"));
      assert(card.matches("黄色三角形。")== (idx==11));
    }
  }
  const TestCard bad{222,0};
  assert(!bad.valid() && !bad.matches("RED circle"));
  puts("PASS: blind synthetic cards at both source sizes, RGB565 reduction, color and shape checks");
}

int main() {
  {
    LinkFault eof, timeout, read, framing;
    eof.read(-9,-9);
    eof.record("rtc_framing");
    eof.record("rtc_peer_down",3);
    assert(!std::strcmp(eof.label(),"rtc_peer_eof") && eof.code()==-9);
    timeout.write(-ETIMEDOUT);
    timeout.read(-9,-9);
    assert(!std::strcmp(timeout.label(),"rtc_write_timeout") && timeout.code()==-ETIMEDOUT);
    read.read(-42,-9);
    assert(!std::strcmp(read.label(),"rtc_read") && read.code()==-42);
    assert(!framing.label() && !framing.code());
    framing.record("rtc_framing");
    assert(!std::strcmp(framing.label(),"rtc_framing"));
  }
  test_cards();
  blocked_proxy();
  reception();
  video_reports();
  media_headroom();
  voice_packets();
  workspace();
  receipts();
  MediaPressure pressure;
  assert(!pressure.draining_write(17));
  pressure.write_at=UINT32_MAX-249;
  assert(pressure.draining_write(509) && !pressure.draining_write(510));
  pressure.feedback(20,39);
  assert(!pressure.space_frames(40));
  pressure.feedback(UINT32_MAX-249,40);
  pressure.feedback(20,5); // transient recovery cannot restart a burst
  assert(pressure.space_frames(1849) && !pressure.space_frames(1850));
  pressure.busy_core=true;
  assert(pressure.space_frames(3000));
  pressure.busy_core=false;
  assert(!pressure.space_frames(3000));
  assert(pressure.poll_rest_ms(19,false)==7);
  pressure.background_http=true;
  assert(pressure.space_frames(3000));
  assert(pressure.poll_rest_ms(19,false)==12);
  assert(pressure.poll_rest_ms(18,false)==7);
  assert(pressure.poll_rest_ms(19,true)==1);
  for (int left=-40; left<=12; ++left)
    assert(pressure.poll_rest_ms(left,false)==1);
  IdlePressure cpu;
  for (bool first : {false,true}) {
    cpu.start(100);
    assert(!cpu.http_room(99) && cpu.http_room(579));
    assert(!cpu.sample(580,first,!first) && !cpu.http_room(580));
    assert(!cpu.sample(581,!first,first) && cpu.http_room(581));
  }
  cpu.start(100);
  assert(!cpu.sender_busy(1199) && cpu.sender_busy(1200));
  assert(!cpu.sample(699,true,false));
  assert(cpu.sample(700,true,false)==1);
  assert(cpu.sample(800,true,true)==1);
  assert(!cpu.sample(951,true,true));
  assert(cpu.sample(4451,false,true)==2);
  assert(!cpu.sender_busy(4451)); // core 0 stalled, sender core is healthy
  assert(cpu.sample(4452,true,true)==1);
  assert(!cpu.sample(4800,true,true));
  assert(Pcmu::encode(0)==0xff && Pcmu::decode(0x7f)==0);
  assert(Pcmu::encode(-32768)==0 && Pcmu::encode(32767)==0x80);
  assert(Pcmu::decode(0)==-32124 && Pcmu::decode(0x80)==32124);
  for (int k=0;k<256;++k)
    if (k!=127) assert(Pcmu::encode(Pcmu::decode(k))==k);
  for (int k=-32768;k<32768;++k) {
    const int error=int(Pcmu::decode(Pcmu::encode(k)))-k;
    assert(error>=-644 && error<=644);
  }
  {
    Pcmu encoder,stream;
    std::array<int16_t,640> pcm{};
    std::array<uint8_t,320> wire{},halves{};
    std::array<int16_t,960> out{};
    for (size_t i=0;i<pcm.size();++i) pcm[i]=i%2 ? 20000 : -20000;
    assert(!encoder.pack(pcm.data(),639,wire.data(),320));
    assert(!encoder.pack(pcm.data(),640,wire.data(),319));
    assert(encoder.pack(pcm.data(),640,wire.data(),320));
    assert(stream.pack(pcm.data(),320,halves.data(),160));
    assert(stream.pack(pcm.data()+320,320,halves.data()+160,160));
    assert(halves==wire);
    assert(stream.unpack(wire.data(),320,out.data(),959,24000)==0);
    assert(stream.unpack(wire.data(),320,out.data(),960,24000)==960);
    assert(stream.unpack(wire.data(),320,out.data(),640,16000)==640);
    assert(out[639]<100 && out[639]>-100);
  }
  assert(inspect("m=audio 9 UDP/TLS/RTP/SAVPF 0\na=rtpmap:0 PCMU/8000",true).pcmu);
  assert(!inspect("m=audio 0 UDP/TLS/RTP/SAVPF 0\na=rtpmap:0 PCMU/8000",true).pcmu);
  {
    PacketReader reader;
    uint8_t out[1];
    int reads=0;
    auto coalesced=[&](uint8_t *buf,int room){
      assert(++reads==1 && room>=21);
      for(int i=0;i<7;++i) {
        buf[3*i]=0;
        buf[3*i+1]=1;
        buf[3*i+2]=i;
      }
      return 21;
    };
    int next=0;
    for(int slack : {12, -2800, 0, 13}) {
      reader.begin_slice(slack);
      for(int n=0;n<(slack==13 ? 3 : 1);++n) {
        assert(reader.next(out,1,coalesced)==1 && out[0]==next);
        ++next;
      }
      assert(reader.exhausted() && reader.next(out,1,coalesced)==0);
      reader.end_slice();
    }
    assert(!reader.sliced() && reader.next(out,1,coalesced)==1 && out[0]==6);
    assert(reads==1);
  }
  for (int chunk=1;chunk<=8;++chunk) {
    const uint8_t stream[]={0,0,0,3,1,2,3,0,1,4,255,255};
    int pos=0, polls=0;
    auto read=[&](uint8_t *p, int n) {
      if (++polls%3==0) return 0;
      int bytes=std::min({n,chunk,int(sizeof stream)-pos});
      std::copy(stream+pos,stream+pos+bytes,p);
      pos+=bytes;
      return bytes;
    };
    PacketReader framed;
    uint8_t out[4]{};
    auto packet=[&]{
      int n=0;
      for (int i=0;i<20 && n==0;++i) n=framed.next(out,sizeof out,read);
      return n;
    };
    assert(packet()==3 && out[0]==1 && out[2]==3);
    assert(packet()==1 && out[0]==4);
    assert(packet()==-1 && packet()==-1);
  }
  {
    PacketReader reader;
    uint8_t out[PacketReader::limit]{};
    int reads=0;
    auto batch=[&](uint8_t *dst,int space) {
      assert(++reads==1 && space>=9);
      const uint8_t both[]={0,2,11,12,0,0,0,1,13};
      std::copy_n(both,sizeof both,dst);
      return int(sizeof both);
    };
    assert(reader.next(out,sizeof out,batch)==2 && out[1]==12);
    assert(reader.next(out,sizeof out,batch)==1 && out[0]==13);
    assert(reads==1);
    // Exercise an incomplete tail followed by a full-size packet.
    int part=0;
    auto tail=[&](uint8_t *dst,int space) {
      if (!part++) {
        const uint8_t first[]={0,1,99,16};
        std::copy_n(first,sizeof first,dst);
        return int(sizeof first);
      }
      assert(space==PacketReader::limit+1);
      dst[0]=0;
      std::fill_n(dst+1,space-1,77);
      return space;
    };
    assert(reader.next(out,sizeof out,tail)==1 && out[0]==99);
    assert(reader.next(out,sizeof out,tail)==PacketReader::limit);
    assert(out[0]==77 && out[sizeof out-1]==77);
  }
  const std::string_view answer =
      "v=0\r\nm=audio 9 UDP/TLS/RTP/SAVPF 111\r\na=rtpmap:111 opus/48000/2\r\n"
      "a=candidate:0 1 UDP 1 192.0.2.1 443 typ host\r\n"
      "a=candidate:1 1 tcp 2 192.0.2.1 443 typ host tcptype passive\r\n"
      "a=candidate:2 1 TCP 3 192.0.2.1 9 typ host tcptype active\r\n"
      "m=video 9 UDP/TLS/RTP/SAVPF 96\na=rtpmap:96 h264/90000\na=recvonly\n"
      "m=application 9 UDP/DTLS/SCTP webrtc-datachannel\r\n";
  auto parsed = inspect(answer,true);
  auto offer=std::string(answer);
  offer.replace(offer.find("a=recvonly"),10,"a=sendonly");
  auto outgoing=active_offer(offer);
  auto offered=inspect(outgoing,false);
  assert(offered.media() && offered.active_tcp==1 && !offered.passive_tcp && !offered.udp);
  assert(outgoing.find("192.0.2.1")==outgoing.npos && active_offer(answer).empty());
  Target target;
  inspect(answer,true,&target);
  assert(!target.port);
  inspect("m=audio 9 RTP/SAVPF 111\na=candidate:1 1 TCP 1 8.8.8.8 443 typ host tcptype passive",true,&target);
  assert(target.port==443 && target.address=="8.8.8.8");
  std::string bundle(answer);
  bundle+="a=candidate:4 1 TCP 2 8.8.4.4 3478 typ host tcptype passive\r\n"
          "a=candidate:5 1 TCP 2 8.8.8.8 443 typ host tcptype passive\r\n"
          "a=fingerprint:sha-256 TEST\r\n";
  inspect(bundle,true,&target);
  auto filtered=selected_answer(bundle,target);
  Target second;
  inspect(bundle,true,&second,target.address);
  assert(second.port==3478 && second.address=="8.8.4.4");
  assert(filtered.find("a=fingerprint:sha-256 TEST")!=filtered.npos);
  assert(inspect(filtered,true).passive_tcp==1 && !inspect(filtered,true).udp);
  assert(filtered.find("8.8.4.4")==filtered.npos && filtered.find("8.8.8.8")!=filtered.npos);
  assert(selected_answer(bundle,{"8.8.8.8",3478}).empty());
  assert(selected_answer(bundle,{"192.0.2.1",443}).empty());
  for (const char *bad: {"192.168.5.7","127.0.0.1","10.1.2.3","0.0.0.0","x","169.254.169.254",
                         "172.25.0.1","100.64.2.3","198.18.0.1","0177.1.2.3","192.0.2.1","1.2.3.4:99"})
    assert(!public_v4(bad));
  assert(parsed.media() && parsed.udp==1 && parsed.passive_tcp==1);
  assert(!inspect(answer,false).media());
  assert(!inspect("m=video 0 RTP/SAVPF 10\na=rtpmap:10 H264/90000",true).h264);
  assert(!inspect("m=video 9 RTP/SAVPF 10\na=rtpmap:10 H264/90000\na=sendonly",true).h264);
  raster(128,96);
  {
    std::vector<uint8_t> copy(224*168*2);
    for (unsigned i=0;i<copy.size();++i) copy[i]=uint8_t((i*2654435761u)>>24);
    const auto original=copy;
    assert(!reduce_for_call(nullptr,copy.size()));
    assert(!reduce_for_call(copy.data(),copy.size()-1));
    assert(reduce_for_call(copy.data(),copy.size()));
    for (unsigned y=0;y<96;++y) for (unsigned x=0;x<128;++x) {
      const auto src=(unsigned((y+0.5)*168/96-0.5)*224+unsigned((x+0.5)*224/128-0.5))*2;
      unsigned r=0,g=0,b=0;
      for (unsigned i:{0,2,448,450}) {
        unsigned c=256*original[src+i]+original[src+i+1];
        r+=c>>11;
        g+=(c>>5)&63;
        b+=c&31;
      }
      const unsigned dest=2*(128*y+x);
      const unsigned expected=((r+2)/4<<11)|((g+2)/4<<5)|((b+2)/4);
      assert(256u*copy[dest]+copy[dest+1]==expected);
    }
    for (unsigned i=128*96*2;i<copy.size();++i) assert(copy[i]==original[i]);
  }
  raster(224,168);
  raster(320,240);
  uint8_t packet[]={0,0,0,1,0x67,12,0,0,1,0x68,33,0,0,0,1,0x65,43};
  assert(independent(packet,sizeof packet));
  for (size_t i=0;i<sizeof packet;++i) assert(!independent(packet,i));
  assert(!independent(packet+5,sizeof packet-5));
  packet[sizeof packet-2]=0x41;
  assert(!independent(packet,sizeof packet));
  Share s;
  for (unsigned call=1; call<=500; ++call) {
    s.begin(call,true);
    auto old=s.permit();
    assert(!s.sent(old) && s.ready(old) && s.sent(old));
    assert(s.toggle(call, true) && !s.sent(old));
    assert(!s.toggle(call, false) && s.toggle(call, true));
    auto current=s.permit();
    assert(!s.sendable(old) && s.ready(current) && s.sent(current));
    s.overload(old);
    assert(s.sendable(current));
    s.overload(current);
    assert(!s.sent(current) && !s.recover(call,10,true));
    assert(!s.recover(call,5009,true) && !s.recover(call,5010,false));
    assert(!s.recover(call,5011,true) && !s.recover(call+1,10011,true));
    if (call%3==0) {
      assert(s.toggle(call,true) && !s.recover(call,10011,true));
    } else {
      assert(s.recover(call,10011,true));
      auto last=s.permit();
      assert(s.ready(last) && s.sent(last));
      s.overload(last);
      assert(!s.recover(call,10012,true) && !s.recover(call,20012,true));
      assert(s.state()==Share::State::Off);
    }
    s.end();
    assert(!s.toggle(call,true) && !s.sent(current));
    s.begin(call+1000,false);
    assert(!s.ready(old) && !s.sent(current));
    s.end();
  }
  puts("Live media: 500 permission cycles, RGB565 BE, I420 and Annex B checks passed");
}
