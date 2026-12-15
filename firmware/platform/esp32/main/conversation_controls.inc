// SPDX-License-Identifier: Apache-2.0
#if PIKOO_CAMERA_COMPANION
void manual_hangup(uint64_t at) {
  history.finish(at, "K1_exit");
  cancel_backend();
#if PIKOO_LIBRARY
  // K1 stops only narration. Retain the previously verified local page.
  if (reader_pending() && library.card && library.card == current_card() &&
      library.page_number + 1 < library.pages.size()) {
    display_text();
    round_standby(true);
  } else
#endif
    round_standby();
  if (agent_ready) family.clear_context();
}

void conversation_press(uint64_t at, Wake cause) {
#if PIKOO_HAS_CAMERA
  if (photo_voice.preparing && round_policy.phase() == RoundPhase::Standby) {
    // K1 can revoke a cold preconnection even while Wi-Fi is coming up.
    photo_voice.hangup();
    return;
  }
#endif
  switch (round_policy.phase()) {
  case RoundPhase::Standby:
  case RoundPhase::Offline:
    if (!muted && audio_enabled && agent_ready) {
#if PIKOO_HAS_CAMERA
      if (camera_active) photo_voice.user_start();
#endif
      round_connect(RoundPrompt::Ringback, at, cause);
    } else
      rgb_failure();
    break;
  case RoundPhase::Connecting:
  case RoundPhase::Connected:
  case RoundPhase::Chat:
  case RoundPhase::Preparing:
  case RoundPhase::Reading:
  case RoundPhase::Greeting:
  case RoundPhase::Farewell:
    manual_hangup(at);
    break;
  default: break;
  }
}
#endif
