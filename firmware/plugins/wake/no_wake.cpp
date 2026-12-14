#include "wake_model.hpp"

bool wake_init() { return false; }
bool wake_feed(const int16_t *, size_t, bool) { return false; }
void wake_reset() {}
uint32_t wake_max_inference_us() { return 0; }
uint32_t wake_inference_count() { return 0; }
float wake_trigger_score() { return 0; }
float wake_score() { return 0; }
float wake_peak_score() { return 0; }
float wake_raw_peak_score() { return 0; }
uint32_t wake_detection_count() { return 0; }
uint32_t wake_error_count() { return 0; }
void wake_trace_start() {}
void wake_capture_start() {}
void wake_cancel_diagnostics() {}
const char *wake_model_identity() { return "none"; }
const char *wake_policy_identity() { return "none"; }
