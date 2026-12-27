// SPDX-License-Identifier: Apache-2.0
#include "proxy_ice.hpp"
#include "live_call.hpp"
#include "esp_timer.h"
#include "tcp.h"
#include "lwip/sockets.h"
#include <algorithm>
#include <cstring>
#include <string>

using pikoo::live_media::IcePipe;
using pikoo::live_media::PacketReader;
namespace {
thread_local IcePipe *selected=nullptr;
IcePipe *pipe_of(tcp_connections_handle_t handle) {
  return reinterpret_cast<IcePipe *>(handle);
}
}
bool IcePipe::pin(esp_transport_handle_t link,pikoo::live_media::Target target) {
  if (!link || tunnel || !pikoo::live_media::public_v4(target.address) ||
      (target.port!=443 && target.port!=3478 && target.port!=5349)) return false;
  remote.family=AF_INET;
  remote.port=target.port;
  if (inet_pton(AF_INET,std::string(target.address).c_str(),remote.ipv4)!=1) return false;
  tunnel=link;
  return true;
}
bool IcePipe::allows(const esp_peer_addr_t *addr) const {
  return tunnel && !failed && addr && addr->family==AF_INET &&
         addr->port==remote.port && !memcmp(addr->ipv4,remote.ipv4,4);
}
void IcePipe::select() { selected=this; }
int IcePipe::write(uint8_t *data,int len) {
  const auto clock=[] { return uint32_t(esp_timer_get_time()/1000); };
  const auto start=clock();
  unsigned waits=0;
  const int n=write_stream(data,len,start,clock,[this] { return !permit || permit->load(); },
      [this,&waits,&clock](uint8_t *bytes,int count,unsigned slice) {
        if (waits) {
          const auto now=clock();
          media_pressure.write_at=now ? now : UINT32_MAX;
        }
        return esp_transport_write(tunnel,reinterpret_cast<char *>(bytes),count,slice);
      },waits);
  const auto end=clock(), duration=end-start;
  if (waits) {
    write_waits+=waits;
    if (n==len) ++write_recovered;
  }
  if (duration>write_peak_ms) write_peak_ms=duration;
  if (duration>=40) media_pressure.lag_at=end ? end : UINT32_MAX;
  if (n<=0 || n>len) { fault.write(n); failed=true; }
  return n;
}
bool IcePipe::finish_pair(bool sent_both) {
  pair_audio=false;
  std::lock_guard<std::mutex> lock(sending);
  if (!sent_both || failed) {
    writer.discard();
    return false;
  }
  return writer.flush([this](uint8_t *data,int n) { return write(data,n); });
}
IcePipe::~IcePipe() {
  if (selected==this) selected=nullptr;
}

// Observe framing only at the SCTP interface of the selected ICE TCP
// peer. The normal DTLS implementation owns authentication and transport.
// The selected peer is pumped and destroyed on this thread only.
extern "C" int __real_dtls_srtp_write(void*,const uint8_t*,size_t);
extern "C" int __real_dtls_srtp_read(void*,uint8_t*,size_t);
extern "C" int __wrap_dtls_srtp_write(void *h,const uint8_t *p,size_t n) {
  const int r=__real_dtls_srtp_write(h,p,n);
  if (selected && h && n && r>0 && size_t(r)==n) {
    if (!selected->association && n>=32 && p[12]==1) selected->association=h;
    if (h==selected->association) selected->receipts.sent(p,n);
  }
  return r;
}
extern "C" int __wrap_dtls_srtp_read(void *h,uint8_t *p,size_t n) {
  const int r=__real_dtls_srtp_read(h,p,n);
  if (selected && h && h==selected->association && r>0 && size_t(r)<=n)
    selected->receipts.received(p,r);
  return r;
}
void IcePipe::flush_receipt() {
  uint8_t ack[SctpReceipts::size]{};
  if (association && !failed && receipts.ack(ack)) {
    const int n=__real_dtls_srtp_write(association,ack,sizeof(ack));
    if (n!=int(sizeof(ack))) {
      fault.record("rtc_receipt",n);
      failed=true;
    }
  }
}

// esp_peer 1.5.8 exposes no structured reception report callback. Observe
// successfully authenticated control packets only. Leave bytes, errors and
// all peer processing unchanged, including during USB loopback.
extern "C" int __real_dtls_srtp_decrypt_rtcp_packet(void *,uint8_t *,int *);
extern "C" int __wrap_dtls_srtp_decrypt_rtcp_packet(void *context,uint8_t *p,int *n) {
  const int size=n ? *n : 0;
  const int result=__real_dtls_srtp_decrypt_rtcp_packet(context,p,n);
  if (!result && selected && n && *n>=4 && *n<=size) {
    using namespace pikoo::live_media;
    selected->video.read(p,*n,stats.video_rtp);
    selected->feedback.read(p,*n,[](AudioReports::Sample report) {
      stats.loss=report.loss;
      if (report.loss>stats.peak_loss) stats.peak_loss=report.loss;
      if (report.behind>stats.peak_behind) stats.peak_behind=report.behind;
      media_pressure.feedback(uint32_t(esp_timer_get_time()/1000),report.behind);
      const auto jitter_ms=report.jitter/8; // PCMU has an 8 kHz RTP clock.
      if (jitter_ms>stats.peak_jitter_ms) stats.peak_jitter_ms=jitter_ms;
      ++stats.reports;
    });
  }
  return result;
}

// esp_peer 1.5.8 defines these as weak transport hooks. Never listen, look up
// an address, or open an unproxied socket. The active ICE TCP port is 9.
// The caller must authenticate the SDP before pinning one passive candidate.
extern "C" {
tcp_connections_handle_t tcp_connections_open(tcp_connections_cfg_t *) {
  if (!selected || selected->attached.exchange(true)) return nullptr;
  return reinterpret_cast<tcp_connections_handle_t>(selected);
}
void tcp_connections_close(tcp_connections_handle_t h) {
  if (auto p=pipe_of(h)) p->attached=false;
}
void tcp_connections_set_recv_timeout(tcp_connections_handle_t h,uint32_t ms) {
  if (auto p=pipe_of(h)) p->wait_ms=std::min(ms,uint32_t(20));
}
int tcp_connections_bind(tcp_connections_handle_t h,esp_peer_addr_t *addr) {
  if (!h || !addr || addr->family==AF_INET6) return -1;
  addr->family=AF_INET;
  addr->port=9;
  return 0;
}
int tcp_connections_start_server(tcp_connections_handle_t h) {
  return h ? 0 : -1;
}
int tcp_connections_connect(tcp_connections_handle_t h,esp_peer_addr_t *addr) {
  auto p=pipe_of(h);
  if (p && p->allows(addr)) { ++p->connects; return 0; }
  if (p) ++p->refused;
  return -1;
}
bool tcp_connections_is_connected(tcp_connections_handle_t h,esp_peer_addr_t *addr) {
  return h && pipe_of(h)->connects && pipe_of(h)->allows(addr);
}
int tcp_connections_send_to(tcp_connections_handle_t h,esp_peer_addr_t *addr,
                            const uint8_t *data,int len,uint8_t) {
  auto p=pipe_of(h);
  if (!p || !data || len<1 || len>PacketReader::limit) return -1;
  ++p->attempts;
  if (!p->allows(addr)) { ++p->refused; return -1; }
  std::lock_guard<std::mutex> lock(p->sending);
  if (p->failed) return -1;
  if (!p->writer.frame(data,len,p==selected && p->pair_audio,
                       [p](uint8_t *bytes,int n) { return p->write(bytes,n); }))
    return -1;
  if (p==selected) {
    p->feedback.sent(data,len);
    p->video.sent(data,len,pikoo::live_media::stats.video_rtp);
  }
  if (data[0]<4) ++p->stun_tx;
  else if (data[0]>=20 && data[0]<=63) ++p->dtls_tx;
  ++p->sent;
  return len;
}
int tcp_connections_recv_from(tcp_connections_handle_t h,esp_peer_addr_t *addr,
                              uint8_t *data,int len,bool nowait) {
  auto p=pipe_of(h);
  if (!p || p->failed || !addr || !data || len<1) return -1;
  if (!p->tunnel || !p->sent) return 0;
  int n=p->reader.next(data,len,[&](uint8_t *buf,int room) {
    ++p->reads;
    int r=esp_transport_read(p->tunnel,reinterpret_cast<char *>(buf),room,
                             (nowait || p->reader.sliced()) ? 0 : int(p->wait_ms.load()));
    if (r<0) p->fault.read(r,ERR_TCP_TRANSPORT_CONNECTION_CLOSED_BY_FIN);
    if (r>0) p->input_bytes+=unsigned(r);
    return r;
  });
  if (n<0) {
    p->fault.record("rtc_framing");
    p->failed=true;
  }
  if (n<=0) return n;
  *addr=p->remote;
  if (data[0]<4) ++p->stun_rx;
  else if (data[0]>=20 && data[0]<=63) ++p->dtls_rx;
  ++p->received;
  return n;
}
int tcp_connections_send_raw_to(tcp_connections_handle_t,esp_peer_addr_t *,
                                const uint8_t *,int) { return -1; }
int tcp_connections_recv_raw_from(tcp_connections_handle_t,esp_peer_addr_t *,
                                  uint8_t *,int,bool) { return -1; }
}
