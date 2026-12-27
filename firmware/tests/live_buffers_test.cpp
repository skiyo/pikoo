// SPDX-License-Identifier: Apache-2.0
#include "pikoo_live_usage.hpp"
#include "pikoo_pcmu_inbox.hpp"
#include "pikoo_scene_sampler.hpp"
#include <cassert>
#include <cstdio>
#include <limits>
#include <random>

namespace {
using namespace pikoo::live_media;
void audio() {
  PcmuInbox<> inbox;
  PcmuPacket next;
  assert(!inbox.take(next));
  std::mt19937 generator(592);
  uint8_t wire[960]{};
  assert(!inbox.push(nullptr,1,16000,1));
  assert(!inbox.push(wire,0,16000,1));
  assert(!inbox.push(wire,1,0,1));
  assert(!inbox.push(wire,961,16000,1));
  assert(!inbox.push(wire,641,24000,1));
  std::memset(wire,255,sizeof wire);
  assert(!PcmuPacket::voiced(wire,sizeof wire));
  wire[959]=Pcmu::encode(-8000);
  assert(PcmuPacket::voiced(wire,sizeof wire));
  for (unsigned rate : {16000u,24000u}) {
    Pcmu expected,decoder;
    const auto max=1920u/(rate/8000);
    int16_t baseline[1920]{}, pcm[1920]{};
    for (unsigned turn=0;turn<12;++turn) {
      for (unsigned i=0;i<48;++i) {
        const unsigned n=i%2 ? max : 160;
        std::memset(wire,int(i),n);
        assert(inbox.push(wire,n,rate,turn*48+i));
      }
      assert(inbox.size()==48 && !inbox.push(wire,160,rate,9999));
      for (unsigned i=0;i<48;++i) {
        assert(inbox.take(next) && next.rate==rate && next.opening==turn*48+i);
        const unsigned n=i%2 ? max : 160;
        assert(next.bytes==n);
        std::memset(wire,int(i),n);
        assert(next.unpack(decoder,pcm)==expected.unpack(wire,n,baseline,1920,rate));
        assert(!std::memcmp(pcm,baseline,n*(rate/8000)*2));
      }
    }
    for (unsigned i=0;i<5000;++i) {
      const auto n=1+generator()%max;
      for (unsigned j=0;j<n;++j) wire[j]=uint8_t(generator());
      assert(inbox.push(wire,n,rate,i) && inbox.take(next));
      const auto samples=expected.unpack(wire,n,baseline,1920,rate);
      assert(next.unpack(decoder,pcm)==samples);
      assert(!std::memcmp(pcm,baseline,samples*sizeof(int16_t)));
    }
    for (unsigned i=0;i<37;++i) assert(inbox.push(wire,160,rate,i));
    inbox.clear();
    assert(!inbox.size() && !inbox.take(next));
  }
}
void accounting() {
  LiveStages s;
  auto &u=s.usage;
  for (double v : {-0.1, std::numeric_limits<double>::quiet_NaN(),
                    std::numeric_limits<double>::infinity(), 3e300})
    u.receive(v,true);
  assert(!u.snapshot().available);
  u.receive(0,false);
  assert(u.snapshot().available && !u.snapshot().final && !u.snapshot().ms);
  u.receive(7.001,false);
  u.receive(7.001,false);
  u.receive(-1,true);
  assert(!u.snapshot().final && u.snapshot().ms==7001);
  u.receive(8.1234,false);
  assert(u.snapshot().ms==8123);
  // The final receipt replaces the provisional one, even if lower.
  u.receive(8.003,true);
  u.receive(9.01,false);
  u.receive(10,true);
  assert(u.snapshot().final && u.snapshot().ms==8003);
  s.first_audio_ms=345; s.close_ack=1;
  s.reset();
  assert(!u.snapshot().available && !s.first_audio_ms && !s.close_ack);
}
void scenes() {
  using D=SceneSampler::Decision;
  SceneSampler scene;
  uint8_t pixels[128*96*2]{};
  uint32_t t=UINT32_MAX-1700;
  auto read=[&](unsigned feedback=0,unsigned delta=1000,bool force=false) {
    t+=delta;
    return scene.inspect(pixels,t,feedback,force);
  };
  for (unsigned i=0;i<2;++i) {
    assert(read()==D::Send); scene.submitted();
  }
  for (int i=0;i<100;++i) {
    assert(read()==D::Skip);
    assert(read()==D::Skip);
    assert(read()==D::Refresh);
    scene.submitted();
  }
  // A rejected refresh must not consume feedback or move the reference.
  assert(read(1)==D::Refresh);
  assert(read(1)==D::Refresh);
  scene.submitted();
  assert(read(1)==D::Skip && read(1,2000)==D::Refresh);
  scene.submitted();
  pixels[0]=0xff; pixels[1]=0xff;
  pixels[2]=0xff; pixels[3]=0xff;
  assert(read(1)==D::Send && read(1)==D::Send);
  scene.submitted();
  assert(read(1)==D::Skip);
  // Shift a tiny high-contrast mark within the same 4x4 tile.
  for (int j=0;j<4;++j) std::swap(pixels[j],pixels[j+4]);
  assert(read(1)==D::Send);
  scene.submitted();
  assert(read(1,1000,true)==D::Send);
  scene.reset();
  assert(read(1)==D::Send);
}
}
int main() {
  audio(); accounting(); scenes();
  puts("Live ingress: 48-packet bursts, 10000 variable-length bit-exact decodes, usage and scene changes passed");
}
