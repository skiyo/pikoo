// SPDX-License-Identifier: Apache-2.0
#pragma once

namespace pikoo {
// Only static labels and numeric diagnostics. No URLs, headers or error text.
struct ConnectionFault {
  const char *stage = nullptr;
  int code = 0;
  const char *reason = nullptr;
};

inline const char *connection_reason(int http, int proxy, ConnectionFault fault) {
  if (http == 401 || http == 403 || proxy == 403 || proxy == 407)
    return "authentication";
  if (http == 429 || proxy == 429)
    return "rate_limit";
  if (fault.reason)
    return fault.reason;
  return "websocket_error";
}
} // namespace pikoo
