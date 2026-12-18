// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "agent_storage.hpp"
#include "mbedtls/base64.h"
#include "mbedtls/platform_util.h"
#include "mbedtls/sha256.h"
#include <cstdio>
#include <cstring>

namespace pikoo {
// Pull-based, bounded transfer. The USB controls task alone owns staging.
// A partial upload never touches the database.
class MemoryTransfer {
  std::string bytes_, digest_;
  size_t expected_ = 0;
  uint64_t expires_ = 0;
  std::string checksum() {
    uint8_t sum[32];
    if (mbedtls_sha256(reinterpret_cast<const unsigned char *>(bytes_.data()),
                       bytes_.size(), sum, 0))
      return {};
    char hexd[65]{};
    for (size_t i = 0; i < 32; ++i)
      snprintf(hexd + 2 * i, 3, "%02x", sum[i]);
    return hexd;
  }
  void cancel() {
    mbedtls_platform_zeroize(bytes_.data(), bytes_.size());
    std::string().swap(bytes_);
    digest_.clear();
    expected_ = 0;
    expires_ = 0;
  }

public:
  bool pending() const { return expires_ != 0; }
  void expire(bool safe, uint64_t at) {
    if (expires_ && (!safe || at > expires_))
      cancel();
  }
  bool accepts(const char *cmd) {
    return !strcmp(cmd, "agent export") || !strcmp(cmd, "memory export") ||
           !strncmp(cmd, "memory part ", 12) ||
           !strncmp(cmd, "memory restore ", 15) ||
           !strncmp(cmd, "memory data ", 12) || !strcmp(cmd, "memory commit") ||
           !strcmp(cmd, "memory close");
  }
  std::string request(const char *cmd, uint64_t at) {
    expire(true, at);
    auto fail = [&]() {
      cancel();
      return std::string("error");
    };
    expires_ = at + 30000;
    if (!strcmp(cmd, "memory close")) {
      cancel();
      return "closed";
    }
    if (!strcmp(cmd, "agent export") || !strcmp(cmd, "memory export")) {
      StoreOp q(StoreOp::Export);
      if (!run_memory(q))
        return fail();
      bytes_ = std::move(q.base);
      expected_ = 0;
      digest_ = checksum();
      if (digest_.empty())
        return fail();
      return "begin " + std::to_string(bytes_.size()) + " " + digest_;
    }
    if (!strncmp(cmd, "memory part ", 12) && !expected_ && !bytes_.empty()) {
      char *end = nullptr;
      size_t at = strtoul(cmd + 12, &end, 10);
      if (!cmd[12] || *end || at >= bytes_.size())
        return fail();
      unsigned char data[257];
      size_t len = 0;
      if (mbedtls_base64_encode(
              data, sizeof data, &len,
              reinterpret_cast<const unsigned char *>(bytes_.data() + at),
              std::min<size_t>(192, bytes_.size() - at)))
        return fail();
      return std::to_string(at) + " " +
             std::string(reinterpret_cast<char *>(data), len);
    }
    if (!strncmp(cmd, "memory restore ", 15)) {
      char *end = nullptr;
      auto n = strtoul(cmd + 15, &end, 10);
      if (!n || n > StoreOp::TransferLimit || *end != ' ' ||
          strlen(end + 1) != 64)
        return fail();
      bytes_.clear();
      expected_ = n;
      digest_ = end + 1;
      return "ready";
    }
    if (!expected_)
      return fail();
    if (!strncmp(cmd, "memory data ", 12)) {
      char *end = nullptr;
      auto n = strtoul(cmd + 12, &end, 10);
      if (n != bytes_.size() || *end != ' ')
        return fail();
      unsigned char data[192];
      size_t len = 0;
      if (mbedtls_base64_decode(data, sizeof data, &len,
                                reinterpret_cast<unsigned char *>(end + 1),
                                strlen(end + 1)) ||
          !len || n + len > expected_)
        return fail();
      bytes_.append(reinterpret_cast<char *>(data), len);
      return std::to_string(bytes_.size());
    }
    if (!strcmp(cmd, "memory commit") && bytes_.size() == expected_ &&
        checksum() == digest_) {
      StoreOp q(StoreOp::Restore);
      q.base = std::move(bytes_);
      auto ok = run_memory(q);
      cancel();
      return ok ? "restored_reboot" : (q.uncertain ? "uncertain" : "error");
    }
    return fail();
  }
};
} // namespace pikoo
