#include "board_audio.hpp"

namespace board {
esp_err_t audio_init(bool) { return ESP_ERR_NOT_SUPPORTED; }
bool audio_sleep() { return true; }
bool audio_powered() { return false; }
uint32_t resume_errors() { return 0; }
bool capture(int16_t *, size_t) { return false; }
bool prepare_capture() { return false; }
bool capture_enabled(bool enabled) { return !enabled; }
void playback_idle(bool) {}
bool prepare_playback(uint32_t) { return false; }
float microphone_level() { return 0; }
float reference_level() { return 0; }
float microphone_peak() { return 0; }
float reference_peak() { return 0; }
float output_level() { return 0; }
bool microphone_active() { return false; }
#if PIKOO_HAS_RGB || PIKOO_CAMERA_COMPANION
float speaker_level() { return 0; }
#endif
uint32_t capture_errors() { return 0; }
uint32_t capture_overruns() { return 0; }
uint32_t playback_errors() { return 0; }
esp_err_t set_volume(int) { return ESP_ERR_NOT_SUPPORTED; }
bool volume_saved() { return false; }
int volume_db() { return 0; }
int volume_register() { return -1; }
bool play(const int16_t *, size_t, uint32_t) { return false; }
void silence() {}
uint32_t generation() { return 0; }
void drain() {}
} // namespace board
