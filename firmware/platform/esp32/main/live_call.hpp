// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_live_media.hpp"
#include "pikoo_live_usage.hpp"
#include "pikoo_pcmu_inbox.hpp"
#include "pikoo_scene_sampler.hpp"
#include "pikoo_rtcp_reports.hpp"
#include <atomic>
#include <string>
namespace pikoo { struct AgentConfig; }
namespace pikoo::live_media {
struct VideoOutput;
// The sender owns the Peer, its proxy tunnel and the PCMU encoder. Never
// wait for a sensor, display, filesystem or the session in this loop.
struct Call {
  unsigned rate;
  uint32_t id;
  bool (*valid)(uint32_t);
  bool (*event)(uint32_t,std::string);
  bool (*speaker)(uint32_t,const uint8_t*,unsigned,unsigned);
  bool (*control)(uint32_t,std::string&,bool&);
  // false requests another pump before this tick. A ready tick with
  // epoch zero transmits silence and never consumes old microphone data.
  bool (*microphone)(uint32_t,int16_t*,uint32_t late_ms,uint32_t &epoch);
  bool (*allowed)(uint32_t,uint32_t);
  void (*uploaded)(unsigned);
  bool (*video)(uint32_t,VideoOutput&,uint32_t);
  void (*note)(uint32_t,const char *,int);
  int fault_code = 0;
  bool entered_chat = false;
};
struct Metrics {
  std::atomic<unsigned> mic{}, silence{}, optional_errors{}, up{}, down{}, frames{}, dropped{}, encode_us{}, slow{}, offered{}, captured{}, rx_full{}, rx_pending{}, rx_peak{}, opened{}, closed{}, peak_gap{};
  std::atomic<unsigned> send_peak_ms{}, expired{}, cancelled{}, video_errors{};
  std::atomic<unsigned> unchanged{}, refreshed{}, sample_us{}, encoded{}, encode_total_ms{};
  std::atomic<unsigned> frame_peak_ms{}, late{}, stale_runs{};
  std::atomic<unsigned> opening_pending_ms{}, opening_peak_ms{};
  std::atomic<unsigned> mic_starvations{};
  std::atomic<unsigned> reports{}, loss{}, peak_loss{}, peak_behind{}, peak_jitter_ms{};
  VideoMetrics video_rtp;
  LiveStages stages;
  std::atomic<unsigned> fu_parts{}, fragmented_frames{};
  std::atomic<int> video_fault{};
};
inline Metrics stats;
void arm();
// ticket is the published preview revision, zero revokes pending work.
void allow_preview(uint32_t ticket);
void offer_preview(uint32_t ticket,const Preview&,uint64_t capture_ms);
bool publish_preview(VideoOutput &output,uint32_t pts,uint32_t ticket,const std::atomic<uint32_t> &current);
extern std::atomic<uint32_t> last_sent, congested;
extern std::atomic<unsigned> fps;
const char *connect(const AgentConfig&,std::string,Call&);
bool send_picture(VideoOutput &output, uint8_t *data,unsigned bytes,uint32_t pts);
} // namespace pikoo::live_media
