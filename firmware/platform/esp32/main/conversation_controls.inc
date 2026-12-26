// SPDX-License-Identifier: Apache-2.0
#if PIKOO_CAMERA_COMPANION
void manual_hangup(uint64_t at) {
  history.finish(at, "manual_exit");
  cancel_backend();
#if PIKOO_LIBRARY
  if (shelf_open) close_library();
#endif
  round_standby();
  if (agent_ready) family.clear_context();
}

void conversation_press(uint64_t at, Wake cause) {
  if (cause.source != Source::K1 || round_policy.phase() != RoundPhase::Standby)
    return;
  if (!muted && audio_enabled && agent_ready)
    round_connect(RoundPrompt::Ringback, at, cause);
  else
    rgb_failure();
}
#endif
