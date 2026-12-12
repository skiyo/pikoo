// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "esp_err.h"

namespace board {
inline constexpr int DefaultSpeakerGain = PIKOO_DEFAULT_GAIN_DB;
inline int gain_ceiling=0;
int stored_speaker_gain();
esp_err_t apply_speaker_gain(int db);
void refresh_speaker_gain_register();
} // namespace board
