#include "pikoo_audio_frames.hpp"
#include "pikoo_core.hpp"
#include <cassert>
#include <iostream>

namespace {
struct Result { unsigned first_ms=0,starved_ms=0;size_t consumed=0; };
Result replay(size_t prefill,uint64_t max_wait) {
  // NET5 reconnect greeting: packet timestamps relative to the one-sample
  // prefix. Sizes and timing only; no user/provider audio is stored here.
  struct Arrival { unsigned at;size_t samples; };
  const Arrival trace[]={{0,1},{62,2640},{600,12480},{621,2880},
                         {1003,8640},{1932,11520}};
  pikoo::Playback playback; pikoo::Playback::Chunk chunk;
  std::vector<int16_t> silence(12480);
  size_t next=0,position=0;bool active=false,started=false;
  Result result;
  // Stop just after the last known arrival; subsequent packet timing is not
  // in this trace and cannot legitimately be invented as an upstream stall.
  for(unsigned ms=0;ms<=1933;++ms) {
    while(next<6&&trace[next].at==ms) {
      assert(playback.append("reply",silence.data(),trace[next].samples));++next;
    }
    unsigned budget=24; // Independent 24 kHz playback clock, 1 ms steps.
    while(budget) {
      if(!active) {
        if(!playback.take(chunk,prefill,ms,max_wait)) {
          if(started)++result.starved_ms;
          break;
        }
        active=true;position=0;
        if(playback.started(chunk)){started=true;result.first_ms=ms;}
      }
      size_t count=std::min<size_t>(budget,chunk.pcm.size()-position);
      position+=count;budget-=count;result.consumed+=count;
      if(position==chunk.pcm.size()){playback.drained(chunk);active=false;}
    }
  }
  size_t received=0;for(const auto &packet:trace)received+=packet.samples;
  assert(result.consumed+playback.queued()+(active?chunk.pcm.size()-position:0)==received);
  return result;
}
}
static void block_bounds() {
  pikoo::Playback p(5163);
  pikoo::Playback::Chunk c;
  std::vector<int16_t> data(4188);
  for (unsigned i=0; i<500; ++i) {
    for (unsigned j=0; j<data.size(); ++j) data[j]=int16_t(j+i);
    assert(p.append("voice",data.data(),data.size(),17));
    assert(p.take(c) && c.opening==17 && c.pcm==data);
    p.drained(c);
  }
  for (size_t i=0; i<p.MaxDescriptors; ++i) assert(p.append("voice",data.data(),1));
  assert(!p.append("voice",data.data(),1) && p.append_error()==pikoo::Playback::AppendError::Metadata);
  p.reset();
  assert(!p.queued() && !p.in_flight());
}
static void wire_pcm() {
  std::string packet;
  int16_t source[960]{}, sink[960]{};
  for (size_t i = 0; i < 960; ++i) source[i] = int16_t(i * 40507u + 19573u);
  for (size_t count = 1; count <= 960; ++count) {
    assert(pikoo::pcm_packet(packet, "pikoo-deadbeef-001-5", source, count));
    constexpr std::string_view prefix =
        R"({"type":"session.input_audio.append","event_id":"pikoo-deadbeef-001-5","audio":")";
    assert(packet.compare(0, prefix.size(), prefix) == 0);
    assert(packet.substr(packet.size() - 2) == "\"}");
    auto data = std::string_view(packet).substr(prefix.size(), packet.size() - prefix.size() - 2);
    assert(pikoo::decode_audio(data, 65536, sink, count * 2, pikoo::decode_pcm_block) == count * 2);
    assert(std::equal(source, source + count, sink));
    assert(!pikoo::decode_audio(data, 65536, sink, count * 2 - 1, pikoo::decode_pcm_block));
  }
  const int16_t known[]{0, 0};
  assert(pikoo::pcm_packet(packet, {}, known, 2));
  assert(packet == R"({"type":"session.input_audio.append","audio":"AAAAAA=="})");
  assert(!pikoo::pcm_packet(packet, "x\"", known, 2) && packet.empty());
  assert(!pikoo::pcm_packet(packet, {}, known, 961));
  for (const char *bad : {"!", "AAAA", "A=AA", "AA=A", "A===", "AA==AA==", "AA/=", "====", "\xff///"})
    assert(!pikoo::decode_audio(bad, 65536, sink, sizeof(sink), pikoo::decode_pcm_block));
  std::vector<int16_t> full(65536 * 3 / 8);
  for (unsigned k = 60; k <= 64; ++k) {
    std::string input(k * 1024, '/');
    assert(pikoo::decode_audio(input, 65536, full.data(), full.size() * 2, pikoo::decode_pcm_block) == k * 768);
    assert(std::all_of(full.begin(), full.begin() + k * 384, [](int16_t v){return v == -1;}));
    input[4095] = '=';
    assert(!pikoo::decode_audio(input, 65536, full.data(), full.size() * 2, pikoo::decode_pcm_block));
  }
}

static void audio_limits() {
  pikoo::PlaybackActivity activity;
  for (int i = 0; i < 5000; ++i) activity.mark();
  assert(activity.consume() && !activity.consume());
  std::vector<int16_t> pcm(65536 * 3 / 8);
  auto decode = [](unsigned char *, size_t space, size_t *written,
                   const unsigned char *data, size_t count) {
    if (count > 4096 || space < count / 4 * 3 || *data == '!') return -1;
    *written = count / 4 * 3;
    return 0;
  };
  auto bytes = [&](const std::string &s) {
    return pikoo::decode_audio(s, 65536, pcm.data(), pcm.size()*2, decode);
  };
  for (unsigned k = 60; k <= 64; ++k)
    assert(bytes(std::string(k*1024, 'A')) == k*768);
  assert(!bytes(std::string(65540, 'A')));
  assert(!bytes(std::string(4096, 'A') + "!AAA"));
  assert(!bytes("AAAA") && !bytes("AAAAA"));
}
int main() {
  // Two minutes of full-duplex PCM should cost the current jitter backlog,
  // not a full 30-second ring. Exercise wrap on the non-page-aligned tail.
  for (unsigned rate : {16000u,24000u}) {
    pikoo::Playback audio;
    assert(audio.set_sample_rate(rate));
    pikoo::Playback::Chunk c;
    std::vector<int16_t> packet(rate/50);
    size_t sent=0,received=0;
    for(unsigned i=0;i<6000;i++) {
      for(auto &v:packet) v=int16_t(sent++ % 32767);
      assert(audio.append("call",packet.data(),packet.size(),i+1));
      if(i<45) continue;
      assert(audio.take(c) && c.opening==i-44);
      for(auto v:c.pcm) assert(v==int16_t(received++ % 32767));
      audio.drained(c);
      assert(audio.resident_bytes()<=7*8192);
    }
    while(audio.take(c)) {
      for(auto v:c.pcm) assert(v==int16_t(received++ % 32767));
      audio.drained(c);
    }
    assert(received==sent);
    audio.reset();
    assert(!audio.resident_bytes());
  }
  // A tail sharing the head page after wrap must not overwrite queued PCM.
  for (size_t limit : {4091u,4096u,4123u,12347u,32768u}) {
    pikoo::Playback audio(limit);
    pikoo::Playback::Chunk c;
    size_t sent=0,received=0;
    for (size_t i=1;i<=700;i++) {
      const auto n=std::min(limit,1+(i*1777)%5100);
      while(audio.queued()+n>limit) {
        assert(audio.take(c));
        for(auto v:c.pcm) assert(v==int16_t(received++ % 32767));
        audio.drained(c);
      }
      std::vector<int16_t> packet(n);
      for(auto &v:packet) v=int16_t(sent++ % 32767);
      assert(audio.append("test",packet.data(),n));
    }
    while (audio.take(c))
      for(auto v:c.pcm) assert(v==int16_t(received++ % 32767));
    assert(received==sent);
  }
  wire_pcm();
  audio_limits();
  block_bounds();
  const auto previous=replay(12000,600);
  const auto fixed=replay(pikoo::Playback::InitialSamples,pikoo::Playback::MaxInitialWaitMs);
  assert(previous.first_ms==600&&previous.starved_ms>=200);
  assert(fixed.first_ms==1003&&fixed.starved_ms==0);
  // Bounded waiting, immediate completed short replies, and cancel/reset are
  // still required. A reconnect must not release a cancelled prefix or PCM.
  pikoo::Playback p;pikoo::Playback::Chunk c;int16_t pcm[240]{};
  assert(p.append("stalled",pcm,240));
  assert(!p.take(c,pikoo::Playback::InitialSamples,100,pikoo::Playback::MaxInitialWaitMs));
  assert(!p.take(c,pikoo::Playback::InitialSamples,1599,pikoo::Playback::MaxInitialWaitMs));
  assert(p.take(c,pikoo::Playback::InitialSamples,1600,pikoo::Playback::MaxInitialWaitMs));
  p.reset();assert(p.append("short",pcm,20));p.done("short");
  assert(p.take(c,pikoo::Playback::InitialSamples,1700,pikoo::Playback::MaxInitialWaitMs));
  p.reset();assert(p.append("old",pcm,240));
  assert(!p.take(c,pikoo::Playback::InitialSamples,2000,pikoo::Playback::MaxInitialWaitMs));
  p.cancel();assert(!p.append("old",pcm,240));
  assert(!p.take(c,pikoo::Playback::InitialSamples,4000,pikoo::Playback::MaxInitialWaitMs));
  p.reset();assert(p.append("new",pcm,240));
  assert(!p.take(c,pikoo::Playback::InitialSamples,4000,pikoo::Playback::MaxInitialWaitMs));
  pikoo::Playback bounded(240);
  assert(!bounded.append("zero",pcm,0));assert(bounded.append_error()==pikoo::Playback::AppendError::Invalid);
  assert(bounded.append("a",pcm,240));
  assert(!bounded.append("b",pcm,1));assert(bounded.append_error()==pikoo::Playback::AppendError::Capacity);
  bounded.done("a");assert(!bounded.append("a",pcm,1));assert(bounded.append_error()==pikoo::Playback::AppendError::Completed);
  bounded.cancel();assert(!bounded.append("a",pcm,1));assert(bounded.append_error()==pikoo::Playback::AppendError::Rejected);
  // Measured cause=4 failure: 7960 ms queued, then 80 ms arrives. It is a
  // valid burst, not a malformed frame; keep it without reconnecting.
  std::vector<int16_t> burst(24000*7960/1000);
  pikoo::Playback old_limit(24000*8),roomy;
  assert(old_limit.append("burst",burst.data(),burst.size()));
  assert(!old_limit.append("burst",burst.data(),1920));
  assert(roomy.append("burst",burst.data(),burst.size()));
  assert(roomy.append("burst",burst.data(),1920));
  assert(roomy.append("burst",burst.data(),burst.size()));
  while(roomy.queued()+240<=pikoo::Playback::MaxQueuedSamples)assert(roomy.append("burst",pcm,240));
  assert(!roomy.append("burst",pcm,240));assert(roomy.append_error()==pikoo::Playback::AppendError::Capacity);
  roomy.cancel();assert(roomy.queued()==0);assert(!roomy.take(c));
  // Preserve wall-clock prefill, queue telemetry and the 30s duration bound
  // at either negotiated rate; reject mid-stream format changes.
  for(unsigned rate:{16000u,24000u}) {
    pikoo::Playback audio;assert(audio.set_sample_rate(rate));
    std::vector<int16_t> first(rate*899/1000,123),tail(rate/1000,123);
    assert(audio.append("native",first.data(),first.size()));
    assert(audio.milliseconds(audio.queued())==899);
    assert(!audio.take(c,audio.initial_samples(),0,1500,true));
    assert(audio.set_sample_rate(rate)); // Duplicate readiness is harmless.
    assert(!audio.set_sample_rate(rate==16000?24000:16000));
    assert(audio.append("native",tail.data(),tail.size()));
    assert(audio.take(c,audio.initial_samples(),1,1500,true));
    assert(c.sample_rate==rate&&audio.started(c));audio.drained(c);
    audio.cancel();assert(audio.queued()==0);
    assert(!audio.take(c));assert(!audio.set_sample_rate(8000));
    assert(audio.set_sample_rate(rate));
    std::vector<int16_t> full(rate*30);
    assert(audio.append("bound",full.data(),full.size()));
    assert(audio.milliseconds(audio.queued())==30000);
    assert(!audio.append("bound",tail.data(),1));
    audio.reset();assert(audio.set_sample_rate(24000));
  }
  std::cout<<"PASS: measured reconnect trace, startup deadline, short reply and stale audio; old starvation="
           <<previous.starved_ms<<" ms, fixed="<<fixed.starved_ms<<" ms\n";
}
