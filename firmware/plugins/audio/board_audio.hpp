#pragma once
#include "esp_err.h"
#include <atomic>
#include <cstddef>
#include <cstdint>
namespace board {
esp_err_t audio_init(bool idle_capture = true);
// Interleaved physical microphone / DAC reference, two 16-bit channels.
bool capture(int16_t *mr, size_t frames);
void capture_enabled(bool enabled);
void playback_idle(bool keep_ready=false);
bool prepare_playback(uint32_t epoch);
float microphone_level();
float reference_level();
float microphone_peak();
float reference_peak();
float output_level();
#if PIKOO_HAS_RGB || PIKOO_CAMERA_COMPANION
bool microphone_active();
float speaker_level();
#endif
uint32_t capture_errors();
uint32_t playback_errors();
esp_err_t set_volume(int db);
bool volume_saved();
int volume_db();
int volume_register();
bool play(const int16_t *mono, size_t samples, uint32_t epoch);
void silence();
uint32_t generation();
void drain();
} // namespace board
