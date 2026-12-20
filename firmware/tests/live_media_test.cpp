// SPDX-License-Identifier: Apache-2.0
#include "pikoo_live_media.hpp"
#include "pikoo_live_sdp.hpp"
#include "pikoo_ice_packet.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <vector>

using namespace pikoo::live_media;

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

int main() {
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
    assert(s.pause_still(old));
    const auto during=s.permit();
    assert(!s.sent(old) && !s.ready(old) && !s.sent(during));
    if (call%2==0) {
      assert(s.toggle(call,false) && !s.resume_still(during));
      assert(!s.toggle(call,false) && s.toggle(call,true));
    } else {
      assert(s.resume_still(during) && !s.resume_still(during));
    }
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
