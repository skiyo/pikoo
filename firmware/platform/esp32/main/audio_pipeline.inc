// SPDX-License-Identifier: Apache-2.0
// Decode output, play prompts and isolate standby wake processing from Live input.

void play_local_pcm(const int16_t *pcm, size_t bytes, uint32_t received_opening=0) {
#if PIKOO_CAMERA_COMPANION
  const bool early = round_policy.phase() == RoundPhase::Connected;
#endif
  if (!session.ready || !active || muted) return;
  const bool voiced =
      std::any_of(pcm, pcm + bytes / 2,
                  [](int16_t sample) { return sample > 100 || sample < -100; });
  if (local_interrupt_gate) {
    // Acknowledgment alone does not delimit played audio. Drop the old tail
    // until the continuous stream also has a short quiet interval.
    local_interrupt_quiet = voiced ? 0 : local_interrupt_quiet + bytes / 2;
    if (local_interrupt_ack &&
        local_interrupt_quiet >= agent_config.audio_rate * 120 / 1000)
      local_interrupt_gate = false;
    return;
  }
  const auto at = now();
  ++received_audio_count;
#if PIKOO_CAMERA_COMPANION
  // Continuous Live output includes silence. Keep brief pauses within the
  // answer, then let the playback queue and DAC drain before opening the mic.
  if ((early || narration != Narration::None) && !voiced &&
      (!local_audio_at || at >= local_audio_at + 200))
    return;
#endif
  std::lock_guard<std::mutex> lock(play_mutex);
#if PIKOO_CAMERA_COMPANION
  if (early && playback.queued() + bytes / 2 > agent_config.audio_rate * 2u) {
    history.finish(at, "early_audio_full");
    fail_queue(5);
    return;
  }
#endif
  uint32_t prompt_call = voiced ? received_opening : 0;
#if PIKOO_CAMERA_COMPANION
  if (voiced) {
    const auto call = call_generation.load();
    if (opening.pre_input(call, at)) {
      prompt_call = call;
      if (opening.first_audio()) {
        ++live_greetings;
        history.greeting(at, true);
      }
    }
  }
#endif
  if (!playback.append(live_stream.id, pcm, bytes / 2, prompt_call)) {
    fail_queue(5);
    return;
  }
#if PIKOO_CAMERA_COMPANION
  if (voiced && narration == Narration::Farewell && !local_audio_at)
    ++live_farewells;
#endif
  agent.memory.queued(playback.epoch(),bytes / 2,voiced,at);
  if (voiced)
    local_audio_at = at;
  playback_peak_samples =
      std::max(playback_peak_samples.load(), playback.queued());
}

void play_local_audio(const std::string &b64) {
  if (!session.ready || !active || muted) return;
  constexpr auto limit = pikoo::LiveAgent::MessageLimit;
  // Session-owned ingress scratch, reused across messages. Avoid a vector
  // allocation on every delta. The playback queue owns all retained samples.
  static std::vector<int16_t> pcm(limit * 3 / 8);
  const auto decode_started = esp_timer_get_time();
  const size_t bytes = pikoo::decode_audio(b64, limit, pcm.data(),
                                         pcm.size() * 2, pikoo::decode_pcm_block);
  pikoo::runtime::decode_us.record(esp_timer_get_time() - decode_started);
  if (!bytes) {
    ++pikoo::runtime::decode_errors;
    fail_queue(4);
    return;
  }
  play_local_pcm(pcm.data(), bytes);
}
#if PIKOO_CAMERA_COMPANION && PIKOO_HAS_AUDIO
struct PromptClip {
  const uint8_t *start, *end;
};

bool play_round_clip(PromptClip clip, uint32_t request, uint32_t generation) {
  for (auto frame = clip.start; frame < clip.end;) {
    if (prompt_request != request || !audio_enabled || voice_exit || muted || stop_request)
      return false;
    const auto samples = std::min<size_t>((clip.end - frame) / 2, 160);
    if (!samples)
      return false;
    int16_t pcm[160];
    std::memcpy(pcm, frame, samples * sizeof(int16_t));
    if (!board::play(pcm, samples, generation))
      return false;
    frame += samples * sizeof(int16_t);
  }
  return true;
}

void play_round_prompt(uint32_t request) {
  extern const uint8_t ringback_start[] asm("_binary_round_ringback_pcm_start");
  extern const uint8_t ringback_end[] asm("_binary_round_ringback_pcm_end");
  extern const uint8_t connected_start[] asm("_binary_round_connected_pcm_start");
  extern const uint8_t connected_end[] asm("_binary_round_connected_pcm_end");
  const PromptClip clips[]{
      {nullptr, nullptr}, {ringback_start, ringback_end},
      {connected_start, connected_end}};

  const auto index = request & PromptMask;
  const auto generation = board::generation();
#if PIKOO_LIVE_VIDEO
  if (index == unsigned(RoundPrompt::Connected)) {
    // Give the processor a head start on its previous filter tail. Neither
    // the microphone nor the network receives samples from this warm-up.
    signal_audio();
    // Warm the converter under the local cue. Only start_listening() can
    // enable RX and pass this call's audio on to the peer. Failed warm-up
    // is retried by the normal, checked capture transition.
    std::lock_guard<std::mutex> lock(capture_policy_mutex);
    if (prompt_request == request && generation == board::generation() &&
        audio_enabled && !muted && !voice_exit && !stop_request && !net_down)
      (void)board::prepare_capture();
  }
#endif
  bool played = false;
  if (index < std::size(clips)) {
    played = play_round_clip(clips[index], request, generation);
  } else {
    const bool failure = index == unsigned(RoundPrompt::Failure);
    int16_t samples[160];
    const int blocks = failure ? 32 : 15;
    played = true;
    for (int block = 0; block < blocks && played; ++block) {
      for (int i = 0; i < 160; ++i) {
        const float t = (block * 160 + i) / 16000.f;
        const float phase = failure ? (block < 16 ? 440.f : 290.f) * t :
                            620*t - 960*t*t;
        if (failure && block >= 13 && block < 18) {
          samples[i] = 0;
          continue;
        }
        samples[i] = 1150 * std::sin(M_PI * t / (blocks * .01f)) *
                     std::sin(2 * M_PI * phase);
      }
      played = prompt_request == request && audio_enabled &&
               board::play(samples, 160, generation);
    }
  }
  board::drain();
  if (played && board::generation() == generation && prompt_request == request) {
    ++prompts_played[index];
    prompt_played = request;
  } else if (prompt_request == request && index == unsigned(RoundPrompt::Connected)) {
    history.finish(now(), "cue_failed");
  }
  quiet_until = now() + 500;
  prompt_complete = request;
}
#endif
#if PIKOO_LIVE_VIDEO
static pikoo::live_media::GreetingClock hello_clock;
static pikoo::live_media::ReplyClock reply_clock;
static pikoo::live_media::duplex::EchoFrames echo_frames;
#endif
[[maybe_unused]] void playback_task(void *) {
#if PIKOO_LIVE_VIDEO
  pikoo::live_media::duplex::Hello greeting;
  pikoo::live_media::duplex::ReplyLevel answering;
#endif
  pikoo::Resampler converter;
  uint32_t current = UINT32_MAX;
  std::string response;
  int64_t last_block = 0;
  bool previous_narration = false;
  unsigned logged_gaps = 0;
  struct Pending {
    std::string id;
    size_t samples;
    uint32_t epoch;
    uint64_t due;
  };
  pikoo::Playback::Chunk chunk;
  chunk.pcm.reserve(pikoo::Playback::PacketSamples);
  std::vector<int16_t> output;
  output.reserve(160);
  std::deque<Pending> pending;
  while (true) {
    health.playback.beat(now());
#if PIKOO_CAMERA_COMPANION
    if (!awake && !tx_enabled && !prompt_pending() && !tone_request &&
        !diagnostic_tone && pending.empty()) {
      pikoo::runtime::audio_active = pikoo::runtime::audio_ms = 0;
      board::playback_idle(false);
      park(health.playback);
      continue;
    }
#endif
    if (tone_request.exchange(false)) {
      std::vector<int16_t> tone(1280);
      for (int i = 0; i < 1280; i++)
        tone[i] = 1800 * std::sin(2 * M_PI * 660 * i / 16000);
      auto epoch = board::generation();
      if (board::play(tone.data(), 1280, epoch)) {
        board::drain();
        if (epoch == board::generation())
          tone_complete = true;
      }
    }
    if (diagnostic_tone.exchange(false)) {
      local_tone_active = true;
      std::vector<int16_t> tone(2880);
      auto epoch = board::generation();
      for (int frequency : {700, 1000}) {
        for (int i = 0; i < 2880; i++)
          tone[i] = 1800 *
                    std::min(1.f, std::min(i / 160.f, (2879 - i) / 160.f)) *
                    std::sin(2 * M_PI * frequency * i / 16000);
        if (!board::play(tone.data(), 2880, epoch))
          break;
        board::drain();
        vTaskDelay(pdMS_TO_TICKS(100));
      }
      board::silence();
      quiet_until = now() + 500;
      local_tone_active = false;
      ESP_LOGI("diag",
               "short tone finished; mic_peak=%.5f ref_peak=%.5f "
               "playback_stack_free=%u; human sound/heat check required",
               board::microphone_peak(), board::reference_peak(),
               unsigned(uxTaskGetStackHighWaterMark(nullptr)));
    }
#if PIKOO_CAMERA_COMPANION && PIKOO_HAS_AUDIO
    const auto request = prompt_request.load();
    if ((request & PromptMask) && request != prompt_complete.load())
      play_round_prompt(request);
#endif
    const bool keep_output_ready = !PIKOO_CAMERA_COMPANION && awake.load() && !muted.load();
    if (keep_output_ready && !net_down) {
      const auto generation = board::generation();
      const auto before = board::playback_errors();
      if (!board::prepare_playback(generation) && before != board::playback_errors() && awake) {
        history.finish(now(), "speaker_prepare");
        net_down = true;
      }
    }
    board::playback_idle(keep_output_ready);
    bool have = false, started = false, narrating = false;
    size_t prefetched = 0;
    {
      std::lock_guard<std::mutex> lock(play_mutex);
      prefetched = playback.queued();
#if PIKOO_CAMERA_COMPANION
      // Hold early Live speech behind the *complete* local cue. Reuse the
      // bounded playback queue and its existing session cancellation epoch.
      const bool hold = voice_exit || stop_request || muted ||
                        round_policy.phase() == RoundPhase::Connected;
#else
      constexpr bool hold = false;
#endif
      pikoo::runtime::audio_ms = playback.milliseconds(prefetched);
      pikoo::runtime::audio_active = prefetched != 0;
      have = !hold && playback.take(chunk, playback.initial_samples(), now(),
                           pikoo::Playback::MaxInitialWaitMs, continuous_audio);
      if (have)
        started = playback.started(chunk);
    }
    if (have) {
      const bool after_narration = previous_narration && !narrating;
      previous_narration = narrating;
      if (current != chunk.epoch || response != chunk.id) {
        converter.reset();
        current = chunk.epoch;
        response = chunk.id;
        last_block = 0;
        logged_gaps = 0;
      }
      const auto errors_before = board::playback_errors();
      const auto generation = board::generation();
      {
        std::lock_guard<std::mutex> lock(play_mutex);
        if (chunk.epoch != playback.epoch())
          continue;
#if PIKOO_CAMERA_COMPANION
        // An urgent key can arrive between take() and reading generation.
        // Do not let a fresh generation briefly restart the amplifier.
        if (voice_exit || muted || stop_request) {
          playback.drained(chunk);
          continue;
        }
#endif
      }
      // Convert only 10 ms at a time. Converting a whole server chunk before
      // feeding I2S creates a silence gap whenever it exceeds the DMA depth.
      bool played = true;
      const size_t block_samples = chunk.sample_rate / 100;
      for (size_t pos = 0; pos < chunk.pcm.size(); pos += block_samples) {
#if PIKOO_CAMERA_COMPANION
        // Retire only pre-input blocks. Never clear the shared Live stream
        // or invalidate a delegation because the child spoke first.
        if (chunk.opening && !opening.valid(chunk.opening)) {
          converter.reset();
#if PIKOO_LIVE_VIDEO
          // Keep the continuous RTP clock and the normal DAC prefill.
          // Only the unplayed suffix of this greeting becomes silence.
          if (rtc_enabled) {
            std::fill(chunk.pcm.begin()+pos,chunk.pcm.end(),0);
            chunk.opening=0;
          } else
#endif
          {
            last_block = 0;
            break;
          }
        }
#endif
        auto entered = esp_timer_get_time();
        if (last_block && entered - last_block > 45000) {
          auto gap = uint32_t(entered - last_block);
          using namespace pikoo::runtime;
          auto reason = audio_gap(gap, after_narration, started, pos != 0,
                                  prefetched > chunk.pcm.size());
          if (reason == AudioGap::Refill) {
            narration_refill_us.record(gap);
          } else {
            if (reason == AudioGap::Local) ++local_gaps;
            else ++supply_gaps;
            ++playback_gaps;
            playback_gap_max_us = std::max(playback_gap_max_us.load(), gap);
            if (logged_gaps++ < 5)
              ESP_LOGW("pikoo", "audio gap us=%lu", (unsigned long)gap);
          }
        }
        auto conversion_started = esp_timer_get_time();
        const size_t count = std::min(block_samples, chunk.pcm.size() - pos);
#if PIKOO_LIVE_VIDEO
        if (rtc_enabled && chunk.opening && opening.sent(chunk.opening)) {
          greeting.render(chunk.opening, chunk.sample_rate, chunk.pcm.data()+pos, count);
          hello_clock.mark(chunk.opening, now());
        }
        const auto reply = rtc_enabled && uploading && !chunk.opening
            ? call_generation.load() : 0;
#endif
        bool written;
        if (chunk.sample_rate == 16000) {
#if PIKOO_LIVE_VIDEO
          if (reply) answering.render(reply, chunk.pcm.data()+pos, count, reply_clock.recent(reply, now()));
#endif
          written = board::play(chunk.pcm.data() + pos, count, generation);
        } else {
          converter.process(chunk.pcm.data() + pos, count, output);
#if PIKOO_LIVE_VIDEO
          if (reply) answering.render(reply, output.data(), output.size(), reply_clock.recent(reply, now()));
#endif
          resample_max_us =
              std::max(resample_max_us.load(),
                       uint32_t(esp_timer_get_time() - conversion_started));
          written = board::play(output.data(), output.size(), generation);
        }
        if (!written) {
          played = false;
          break;
        }
        last_block = esp_timer_get_time();
        if (started) {
          ESP_LOGI("pikoo",
                   "audio first block queued samples=%u rate=%u prefill_ms=%u",
                   unsigned(chunk.pcm.size()), chunk.sample_rate,
                   unsigned(prefetched * 1000 / chunk.sample_rate));
          playback_activity.mark();
          started = false;
        }
      }
      if (played) {
        pending.push_back(
            {chunk.id, chunk.pcm.size(), chunk.epoch, now() + board::PlaybackDrainMs});
      } else {
        std::lock_guard<std::mutex> lock(play_mutex);
        if (chunk.epoch == playback.epoch()) {
          // The driver may increment its generation before returning an
          // I2S failure. Retire the taken chunk even in that case.
          playback.drained(chunk);
          if (board::playback_errors() != errors_before ||
              generation == board::generation()) {
            playback.reset();
            fail_queue(6);
          }
        }
      }
    } else
      vTaskDelay(pdMS_TO_TICKS(5));
    {
      std::lock_guard<std::mutex> lock(play_mutex);
      while (!pending.empty() && pending.front().due <= now()) {
        auto &p = pending.front();
        playback.drained(p.id, p.samples, p.epoch);
        pending.pop_front();
      }
      if (!playback.completed().empty()) playback_activity.mark();
      if (playback.exhausted())
        fail_queue(7);
    }
  }
}
#if PIKOO_HAS_AUDIO
std::atomic<uint32_t> afe_epoch{UINT32_MAX};
#if PIKOO_LIVE_VIDEO
bool prepare_front_end() {
  return uploading || (round_policy.phase()==RoundPhase::Connected &&
      !muted && !voice_exit && !stop_request && !net_down);
}
#endif
void capture_task(void *) {
  int count = afe->get_feed_chunksize(afe_data);
  std::vector<int16_t> pcm(count * 2);
#if PIKOO_LIVE_VIDEO
  static EXT_RAM_BSS_ATTR int16_t zero_pair[2*512]{};
  uint32_t primed=UINT32_MAX;
  static EXT_RAM_BSS_ATTR int16_t low_band[512];
  pikoo::live_media::duplex::NearVoice near_voice;
  pikoo::live_media::duplex::ReplyOverlap overlap;
#endif
  LocalWakeAudio local{};
  uint32_t sequence = 0;
  unsigned failures = 0;
  while (true) {
    health.capture.beat(now());
#if PIKOO_LIVE_VIDEO
    // Only this task feeds the AFE. Run the synthetic primer while the
    // connected cue is playing, before RX can accumulate DMA descriptors.
    const auto requested=stream_epoch.load();
    if (primed!=requested && afe_epoch==requested && prepare_front_end()) {
      for (unsigned i=0;i<pikoo::live_media::FrontEndPrimer::Blocks;++i)
        afe->feed(afe_data,zero_pair);
      primed=requested;
      continue;
    }
#endif
#if PIKOO_CAMERA_COMPANION
    if (!board::microphone_active()) {
      failures = 0;
      park(health.capture);
      continue;
    }
#endif
    const auto epoch = stream_epoch.load();
    const bool wake_only = local_wake_capture();
#if PIKOO_LIVE_VIDEO
    // Do not consume the leading RX block only to discard it during the
    // asynchronous AFE reset. The DMA ring holds it until the reset completes.
    if (!wake_only && (!uploading || epoch != afe_epoch || primed!=epoch)) {
      park(health.capture);
      continue;
    }
#endif
    if (board::capture(pcm.data(), count)) {
      failures = 0;
      captured_samples += count;
      if (PIKOO_CAMERA_COMPANION && (epoch != stream_epoch ||
          wake_only != local_wake_capture()))
        continue;
      if (!PIKOO_CAMERA_COMPANION || (!wake_only && uploading && epoch == afe_epoch)) {
#if PIKOO_LIVE_VIDEO
        const auto call = call_generation.load();
        if (rtc_enabled) {
          const float reference = board::reference_level()*32768;
          const float mic = board::microphone_level()*32768;
          const auto at = now();
          bool separated = hello_clock.recent(call, at);
          if (separated) {
            if (near_voice.separate(call, pcm.data(), count, low_band, mic, reference))
              opening.overlap(call);
          } else {
            const bool lower = reply_clock.recent(call, at);
            if (overlap.detect(call, pcm.data(), count, low_band, mic, reference, lower))
              reply_clock.mark(call, at);
            separated = overlap.isolated() || (lower && reference < 8);
          }
          echo_frames.publish(epoch, count, {reference, separated});
          pikoo::live_media::duplex::reserve_headroom(pcm.data(),count);
        }
#endif
        afe->feed(afe_data, pcm.data());
      }
      if (wake_queue && wake_only) {
        local.epoch = epoch;
        local.sequence = ++sequence;
        local.count = count;
        for (int i = 0; i < count; ++i)
          local.pcm[i] = pcm[2 * i];
        if (xQueueSend(wake_queue, &local, 0) != pdTRUE) {
          ++wake_dropped;
          xQueueReset(wake_queue);
          xQueueSend(wake_queue, &local, 0);
        }
        xTaskNotifyGive(process_handle);
      }
    } else {
      if (!board::microphone_active()) failures = 0;
      else if (++failures == 3 && uploading && epoch == stream_epoch) {
        history.finish(now(), "microphone_read");
        uploading = false;
        net_down = true;
      }
      ++sequence; // I2S gaps break the model's recurrent history.
      vTaskDelay(pdMS_TO_TICKS(10));
    }
  }
}
void processing_task(void *) {
  bool was_awake = true;
  uint32_t wake_sequence = 0, wake_epoch = UINT32_MAX;
  LocalWakeAudio local{};
  std::vector<int16_t> packet(upload_samples);
  size_t used = 0;
  uint32_t packet_epoch = 0;
#if PIKOO_LIVE_VIDEO
  bool packet_speech = false;
  pikoo::live_media::FrontEndPrimer primer;
  static EXT_RAM_BSS_ATTR int16_t adjusted[1024];
  pikoo::live_media::duplex::SpeechLevel uplink;
#endif
  const auto process_wake = [&](uint32_t epoch) {
    const bool listening = wake_queue && local_wake_capture();
    if (listening) {
      if (was_awake) {
        wake_reset();
        wake_sequence = 0;
        xQueueReset(wake_queue);
      }
      pikoo::pump_bounded(
          2, [&] { return xQueueReceive(wake_queue, &local, 0) == pdTRUE; },
          [&] {
            if (local.epoch != epoch || !local_wake_capture())
              return;
            if (wake_epoch != local.epoch ||
                (wake_sequence && local.sequence != wake_sequence + 1)) {
              wake_reset();
            }
            wake_epoch = local.epoch;
            wake_sequence = local.sequence;
            const auto at = now();
            const bool testing = local_wake_test();
            if (wake_feed(local.pcm, local.count) && !testing && local_wake_capture()) {
              float energy = 0;
              for (unsigned i = 0; i < local.count; ++i)
                energy += float(local.pcm[i]) * local.pcm[i];
              post_wake({Source::Keyword, epoch, at, wake_trigger_score(),
                         std::sqrt(energy / local.count) / 32768.f});
            }
          });
    } else if (wake_queue) {
      xQueueReset(wake_queue);
      wake_sequence = 0;
    }
    was_awake = !listening;
  };
  while (true) {
    health.processing.beat(now());
#if PIKOO_CAMERA_COMPANION
    const auto fetch_epoch = stream_epoch.load();
    process_wake(fetch_epoch);
#if PIKOO_LIVE_VIDEO
    const bool prepare=prepare_front_end();
#else
    const bool prepare=uploading;
#endif
    if (prepare && afe_epoch != fetch_epoch) {
      // The capture worker cannot feed a new generation until this reset.
      if (afe->reset_buffer) afe->reset_buffer(afe_data);
#if PIKOO_LIVE_VIDEO
      if (afe->reset_vad) afe->reset_vad(afe_data);
      primer.arm(afe->get_feed_chunksize(afe_data));
#endif
      afe_epoch = fetch_epoch;
#if PIKOO_LIVE_VIDEO
      if (capture_handle) xTaskNotifyGive(capture_handle);
#endif
      used = 0;
    }
    if (!uploading) {
      used = 0;
      if (!local_wake_capture() || !uxQueueMessagesWaiting(wake_queue))
        park(health.processing);
      continue;
    }
#endif
    auto r = afe->fetch_with_delay(afe_data, pdMS_TO_TICKS(100));
    if (!r || r->ret_value != ESP_OK)
      continue;
#if PIKOO_CAMERA_COMPANION
    if (fetch_epoch != stream_epoch || !uploading)
      continue;
#endif
    size_t samples = r->data_size / 2;
    const int16_t *processed=r->data;
#if PIKOO_LIVE_VIDEO
    const unsigned skip=primer.skip(samples);
    if (skip==samples) continue;
    processed+=skip;
    samples-=skip;
#endif
    processed_samples += samples;
    float power = 0;
    for (size_t j = 0; j < samples; j++)
      power += float(processed[j]) * processed[j];
    const float level = samples ? std::sqrt(power / samples) / 32768.f : 0;
    processed_level = level;
    const auto epoch = stream_epoch.load();
#if PIKOO_LIVE_VIDEO
    // Never re-label the preceding generation if a key arrived while the
    // processor was measuring this block.
    if (epoch != fetch_epoch) continue;
#endif
    if (muted) {
      used = 0;
      continue;
    }
    if (!PIKOO_CAMERA_COMPANION)
      process_wake(epoch);
    if (uploading) {
      if (r->vad_state == VAD_SPEECH && board::microphone_level() > .001f) {
        speech_at = now();
      }
#if PIKOO_CAMERA_COMPANION
      const auto call = call_generation.load();
      bool near_end = r->vad_state == VAD_SPEECH && level > .002f;
#if PIKOO_LIVE_VIDEO
      if (rtc_enabled && samples <= std::size(adjusted)) {
        const auto echo = echo_frames.fetch(epoch, samples,
            {board::reference_level()*32768, hello_clock.recent(call, now())});
        near_end = uplink.apply(epoch, processed, adjusted, samples,
                                r->vad_state == VAD_SPEECH, echo.reference,
                                echo.separated, opening.valid(call));
        processed = adjusted;
      }
#endif
      if (epoch != stream_epoch || !uploading || muted) continue;
      opening.speech(call, now(), samples, near_end);
#endif
      if (packet_epoch != epoch) {
        used = 0;
        packet_epoch = epoch;
      }
      size_t pos = 0;
      while (pos < samples) {
        size_t n = std::min<size_t>(upload_samples - used, samples - pos);
#if PIKOO_LIVE_VIDEO
        // A packet can straddle several AFE frames. Even a quiet consonant
        // marked by just one of them must survive pause compaction.
        packet_speech = (used && packet_speech) || r->vad_state == VAD_SPEECH;
#endif
        memcpy(packet.data() + used, processed + pos, n * 2);
        used += n;
        pos += n;
        if (used == upload_samples) {
          Upload u{};
          u.epoch = epoch;
          u.count = upload_samples;
#if PIKOO_LIVE_VIDEO
          u.speech = packet_speech;
#endif
          memcpy(u.pcm, packet.data(), upload_samples * sizeof(int16_t));
          used = 0;
          if (!xQueueSend(upload_queue, &u, 0))
            fail_queue(8);
          else xTaskNotifyGive(sender_handle);
          upload_peak_frames =
              std::max(upload_peak_frames.load(),
                       size_t(uxQueueMessagesWaiting(upload_queue)));
        }
      }
    } else
      used = 0;
  }
}
#endif
