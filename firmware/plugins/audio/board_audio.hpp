#pragma once
#include "esp_err.h"
#include <atomic>
#include <cstddef>
#include <cstdint>
namespace board {
// The duplex channel shares its descriptor count across input and output.
// Budget for both the queued 10 ms blocks and the one being played.
#if PIKOO_LIVE_VIDEO
constexpr unsigned AudioDmaBlocks = 6;
uint32_t amplifier_retries();
#else
constexpr unsigned AudioDmaBlocks = 4;
#endif
constexpr unsigned PlaybackDrainMs = AudioDmaBlocks > 5 ? 10*AudioDmaBlocks : 50;
esp_err_t audio_init(bool idle_capture = true);
// Interleaved physical microphone / DAC reference, two 16-bit channels.
bool capture(int16_t *mr, size_t frames);
// Settle the ADC only. Does not enable RX, publish samples or change policy.
bool prepare_capture();
bool capture_enabled(bool enabled);
bool audio_sleep();
bool audio_powered();
uint32_t resume_errors();
void playback_idle(bool keep_ready=false);
bool prepare_playback(uint32_t epoch);
float microphone_level();
float reference_level();
float microphone_peak();
float reference_peak();
float output_level();
bool microphone_active();
#if PIKOO_HAS_RGB || PIKOO_CAMERA_COMPANION
float speaker_level();
#endif
uint32_t capture_errors();
uint32_t capture_overruns();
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
