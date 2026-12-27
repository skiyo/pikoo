// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "esp_transport.h"
#include "esp_peer_types.h"
#include "live_fault.hpp"
#include "pikoo_live_sdp.hpp"
#include "pikoo_ice_packet.hpp"
#include "pikoo_rtcp_reports.hpp"
#include "pikoo_sctp_receipts.hpp"
#include <atomic>
#include <mutex>

namespace pikoo::live_media {
// One peer, one authenticated proxy stream. The peer never owns this stream.
// Declare before the peer and destroy after esp_peer_close has returned.
struct IcePipe {
  esp_transport_handle_t tunnel=nullptr;
  esp_peer_addr_t remote{};
  PacketReader reader;
  std::mutex sending;
  std::atomic<bool> attached{false}, failed{false};
  std::atomic<unsigned> wait_ms{1}, sent{0}, received{0}, refused{0};
  std::atomic<unsigned> connects{0}, attempts{0}, reads{0}, input_bytes{0};
  LinkFault fault;
  const std::atomic<uint64_t> *permit=nullptr;
  std::atomic<unsigned> write_waits{}, write_recovered{}, write_peak_ms{};
  std::atomic<unsigned> dtls_tx{0},dtls_rx{0},stun_tx{0},stun_rx{0};
  PacketWriter writer;
  AudioReports feedback;
  VideoReports video;
  // Only the thread owning this peer may request a paired audio write.
  bool pair_audio=false;
  int write(uint8_t *data,int len);
  bool finish_pair(bool sent_both);
  bool pin(esp_transport_handle_t link,Target t);
  bool allows(const esp_peer_addr_t *addr) const;
  void select();
  SctpReceipts receipts;
  void *association=nullptr;
  void flush_receipt();
  ~IcePipe();
};
} // namespace pikoo::live_media
