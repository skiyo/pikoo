// SPDX-License-Identifier: Apache-2.0
#if PIKOO_CAMERA_COMPANION
void conversation_press(uint64_t at, Wake cause) {
#if PIKOO_HAS_CAMERA
  if (camera_active) {
    if (photo_voice.preparing && (round_policy.phase() == RoundPhase::Preparing ||
                                  round_policy.phase() == RoundPhase::Connecting)) {
      // Explicit K2 takes over an outstanding photo-only connection.
      const bool speaking = photo_voice.submitted != 0;
      photo_voice.user_start();
      if (voice_connected) {
        if (speaking) agent.interrupt(at);
        start_listening();
      }
      return;
    }
    photo_voice.user_start();
  }
#endif
  switch (round_policy.phase()) {
  case RoundPhase::Standby:
  case RoundPhase::Offline:
    if (!muted && audio_enabled && agent_ready)
      round_connect(RoundPrompt::Ringback, at, cause);
    else
      rgb_failure();
    break;
  case RoundPhase::Connecting:
  case RoundPhase::Connected:
    history.finish(at, "K2_cancel");
    round_standby();
    break;
  case RoundPhase::Chat:
  case RoundPhase::Preparing:
  case RoundPhase::Reading:
  case RoundPhase::Greeting:
  case RoundPhase::Farewell:
    if (voice_connected && !muted && !net_down && !overflow) {
      if (round_policy.phase() == RoundPhase::Greeting && !round_policy.received()) {
        history.finish(at, "K2_cancel");
        round_standby();
        break;
      }
      if (round_policy.phase() != RoundPhase::Chat || session.state == State::Speaking ||
          (local_audio_at && at >= local_audio_at && at - local_audio_at < 900) ||
          board::speaker_level() > .003f || backend.busy() || agent.working())
        agent.interrupt(at);
      start_listening();
    }
    break;
  default: break;
  }
}
#endif
