// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <string_view>
#include <string>
#include <cstddef>
#include <cstdint>

namespace pikoo::live_media {

// Capabilities only. Never retain or print candidate addresses, ICE credentials,
// fingerprints, SDP, session tickets or channel contents in diagnostics.
struct Description {
  bool audio = false, pcmu = false, h264 = false, events = false;
  unsigned udp = 0, passive_tcp = 0, active_tcp = 0;
  bool media() const { return audio && h264 && events; }
};
struct Target {
  std::string_view address;
  uint16_t port = 0;
};

inline bool public_v4(std::string_view address) {
  unsigned ip[4]{};
  for (unsigned i=0;i<4;i++) {
    const auto dot=address.find('.');
    if ((dot==address.npos)!=(i==3)) return false;
    auto octet=address.substr(0,dot);
    if (octet.empty() || octet.size()>3 || (octet.size()>1 && octet.front()=='0')) return false;
    for (char c:octet) {
      if (c<'0' || c>'9') return false;
      ip[i]=ip[i]*10+unsigned(c-'0');
    }
    if (ip[i]>255) return false;
    if (i!=3) address.remove_prefix(dot+1);
  }
  const auto a=ip[0], b=ip[1], c=ip[2];
  return a!=0 && a!=10 && a!=127 && a<224 &&
         !(a==100 && b>=64 && b<128) && !(a==169 && b==254) &&
         !(a==172 && b>=16 && b<32) &&
         !(a==192 && (b==168 || b==0 || (b==88 && c==99))) &&
         !(a==198 && (b==18 || b==19 || (b==51 && c==100))) &&
         !(a==203 && b==0 && c==113);
}

inline bool same_ci(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (size_t i=0; i<a.size(); ++i) {
    auto lower=[](char c){ return c >= 'A' && c <= 'Z' ? c+32 : int(c); };
    if (lower(a[i]) != lower(b[i])) return false;
  }
  return true;
}

inline std::string_view word(std::string_view &line) {
  while (!line.empty() && line.front()==' ') line.remove_prefix(1);
  const auto n = line.find(' ');
  auto result = line.substr(0,n);
  line = n==line.npos ? std::string_view{} : line.substr(n+1);
  return result;
}

// For the preflight report only. This is not a substitute for the peer's
// own codec negotiation, ICE candidate validation or DTLS verification.
inline Description inspect(std::string_view sdp, bool answer, Target *target=nullptr,
                           std::string_view skip={}) {
  if (target) *target={};
  Description out;
  if (sdp.size() > 32768 || sdp.find('\0')!=sdp.npos) return out;
  std::string_view kind;
  bool enabled=false, active=false, opus=false, pcmu=false, video=false, events=false;
  auto finish=[&] {
    if (!enabled || !active) return;
    if (kind=="audio") {
      out.audio |= opus || pcmu;
      out.pcmu |= pcmu;
    }
    if (kind=="video") out.h264 |= video;
    if (kind=="application") out.events |= events;
  };
  while (!sdp.empty()) {
    auto n=sdp.find('\n');
    auto line=sdp.substr(0,n);
    sdp=n==sdp.npos ? std::string_view{} : sdp.substr(n+1);
    if (!line.empty() && line.back()=='\r') line.remove_suffix(1);
    if (line.substr(0,2)=="m=") {
      finish();
      line.remove_prefix(2);
      kind=word(line);
      const auto port=word(line);
      enabled=!port.empty() && port!="0";
      active=true;
      opus=pcmu=video=false;
      events=line.find("webrtc-datachannel")!=line.npos;
    } else if (line=="a=inactive" ||
               (kind=="audio" && (line=="a=recvonly" || line=="a=sendonly")) ||
               (kind=="video" && line==(answer?"a=sendonly":"a=recvonly"))) {
      active=false;
    } else if (line.substr(0,9)=="a=rtpmap:") {
      const auto payload=word(line);
      auto name=word(line);
      pcmu |= payload=="a=rtpmap:0" && (same_ci(name,"PCMU/8000") || same_ci(name,"PCMU/8000/1"));
      opus |= same_ci(name,"opus/48000/2");
      video |= same_ci(name,"H264/90000");
    } else if (line.substr(0,12)=="a=candidate:" && enabled) {
      word(line);
      if (word(line)!="1") continue;
      auto proto=word(line);
      word(line);
      const auto host=word(line);
      const auto port=word(line);
      if (port.empty() || port=="0" || word(line)!="typ" || word(line).empty()) continue;
      if (same_ci(proto,"udp")) ++out.udp;
      if (same_ci(proto,"tcp")) {
        while (!line.empty()) {
          const auto field=word(line), value=word(line);
          if (field=="tcptype" && value=="passive") {
            ++out.passive_tcp;
            const uint16_t service=port=="443" ? 443 : port=="3478" ? 3478 :
                                   port=="5349" ? 5349 : 0;
            if (answer && target && service && host!=skip && public_v4(host) &&
                (!target->port || (service==443 && target->port!=443)))
              *target={host,service};
            break;
          }
          if (field=="tcptype" && value=="active") ++out.active_tcp;
        }
      }
    }
  }
  finish();
  return out;
}

// The lab has one outbound ICE TCP route and no listener. Advertise only
// that active transport on the peer's synthetic interface. RFC 6544 section
// 4.5 uses discard port 9 for an active candidate. Keep ICE and DTLS
// attributes byte-for-byte and do not advertise unsupported UDP checks.
inline std::string active_offer(std::string_view sdp) {
  if (!inspect(sdp,false).media()) return {};
  std::string out;
  bool advertised=false, section=false;
  while (!sdp.empty()) {
    const auto n=sdp.find('\n');
    auto line=sdp.substr(0,n);
    sdp=n==sdp.npos ? std::string_view{} : sdp.substr(n+1);
    if (!line.empty() && line.back()=='\r') line.remove_suffix(1);
    if (line.find('\r')!=line.npos) return {};
    if (line.substr(0,2)=="m=") section=false;
    if (line.substr(0,12)=="a=candidate:") {
      if (!section) {
        out+="a=candidate:1 1 tcp 2128609279 127.0.0.1 9 typ host tcptype active\r\n";
        advertised=section=true;
      }
      continue;
    }
    out.append(line).append("\r\n");
  }
  if (!advertised) return {};
  return out;
}

// Pin the ICE checklist to the single candidate from the authenticated
// answer for which an HTTPS CONNECT has succeeded. No DNS, trickle or
// fallback to an unapproved interface. Retain the original fingerprint.
inline std::string selected_answer(std::string_view sdp, Target selected) {
  if (!selected.port || !public_v4(selected.address) || !inspect(sdp,true).media()) return {};
  std::string result;
  bool found=false;
  while (!sdp.empty()) {
    auto n=sdp.find('\n');
    auto line=sdp.substr(0,n);
    sdp=n==sdp.npos ? std::string_view{} : sdp.substr(n+1);
    if (!line.empty() && line.back()=='\r') line.remove_suffix(1);
    if (line.find('\r')!=line.npos) return {};
    if (line.substr(0,12)=="a=candidate:") {
      Target t;
      std::string probe="m=audio 9 UDP/TLS/RTP/SAVPF 111\r\n";
      probe.append(line);
      inspect(probe,true,&t);
      if (t.port!=selected.port || t.address!=selected.address) continue;
      found=true;
    }
    result.append(line).append("\r\n");
  }
  if (!found) return {};
  return result;
}
} // namespace pikoo::live_media
