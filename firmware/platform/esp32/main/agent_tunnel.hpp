// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "connection_fault.hpp"
#include "runtime_metrics.hpp"
#include "esp_transport.h"
#include "pikoo_config.hpp"
namespace pikoo {
// Exclusive is only for an HttpClient whose worker owns *all* TLS access
// from setup through destruction. WebSocket and ICE keep the shared lock.
enum class TransportAccess { Shared, Exclusive };
// A cold HTTPS proxy path has two handshakes. The background worker
// yields to real-time media throughout both. Keep one shared setup budget.
inline constexpr int BackgroundConnectMs = 24000;
esp_transport_handle_t service_transport(
    const NetworkConfig &network, TransportAccess access = TransportAccess::Shared);
void measure_transport(esp_transport_handle_t, runtime::Network &);
// Absolute monotonic time in ms, or zero for the ordinary per-I/O limits.
void set_setup_deadline(esp_transport_handle_t transport, uint64_t deadline_ms);
ConnectionFault tunnel_fault(esp_transport_handle_t transport);
int tunnel_status(esp_transport_handle_t transport);
void abort_tunnel(esp_transport_handle_t transport);
#if PIKOO_LIVE_VIDEO
// HTTP/1.1 status at the conventional RFC 9298 template. No UDP payload.
int udp_upgrade_status(const NetworkConfig &network);
// One authenticated HTTPS CONNECT. DTLS-SRTP runs inside this tunnel.
esp_transport_handle_t ice_tunnel(const NetworkConfig &network);
#endif
}
