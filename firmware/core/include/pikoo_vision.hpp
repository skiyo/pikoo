// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "pikoo_backend.hpp"
#include <string_view>

namespace pikoo {
std::string visual_question(const std::string &transcript);
HttpRequest vision_request(const AgentConfig &config, uint32_t id,
                           uint64_t deadline, const std::string &question,
                           std::string_view jpeg_base64);
std::string vision_answer(const HttpResult &result);
} // namespace pikoo
