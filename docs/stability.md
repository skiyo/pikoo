# Audio Board diagnostics and hardware acceptance

**English** | [简体中文](stability.zh-CN.md) · [Controls](audio-board.md) · [Maintenance](firmware.md) · [Documentation](README.md)

For `waveshare-audio-v1.1` with `camera_companion`. The wake detector retains its single model, three-frame mean and `679/768` threshold. Check the actual board, power source and enclosure before interpreting a field report.
## Unexpected calls and missing greetings

Start with `status` and `session trace`. Record the profile, boot ID, reset reason, call ID, source and first disconnect reason. Never share raw serial output or private settings. A normal call starts with `K1`. A confirmed reading is a separate `file_read` operation. A reboot, short press, camera tap or keyword alone must not dial.

The connected cue precedes capture. A speaking child suppresses the optional hello. Check `microphone_mode=live`, `uploading` and growing `uploaded_samples`. Separate the greeting request from received audio and audible playback. On failure inspect the first reason before changing the model or gain.

## Physical runs

**Real calls share sound and possibly live images and may incur charges.** Use test objects, an adult speaker and an approved network. The watcher reads allowlisted status only. It does not press a key, run a microphone test or make a call. Replace PORT and use a new private output file per run.

```sh
python tools/stability.py watch --port PORT --setup both --seconds 259220 --out quiet.jsonl
python tools/stability.py audit quiet quiet.jsonl
python tools/stability.py watch --port PORT --setup both --seconds 120 --out wake-test.jsonl
python tools/stability.py audit wake-test wake-test.jsonl
python tools/stability.py watch --port PORT --setup both --seconds 10800 --out cycles.jsonl
python tools/stability.py audit cycles cycles.jsonl
python tools/stability.py watch --port PORT --setup both --seconds 3600 --out both.jsonl
python tools/stability.py audit matrix both.jsonl screen.jsonl camera.jsonl neither.jsonl
python tools/stability.py watch --port PORT --setup both --seconds 70 --out camera-chat.jsonl
python tools/stability.py audit camera-chat camera-chat.jsonl
```

- Quiet standby requires 72 hours without a reset, network traffic, capture, inference or unexpected light. Run the separate local wake test only during its explicit USB window.
- For the matrix, power down before changing hardware. Collect ten distinct physical K1 chats for each of `both`, `screen`, `camera` and `neither`. Use the corresponding setup name and output path. No display means no image sharing. Verify that an unavailable camera leaves speech usable.
- The cycles audit requires 200 consecutive calls returning to standby. Check manual cancellation in dialling, chat and goodbye separately. A reconnect or dropped samples invalidate continuous evidence.

## Camera and voice on the same board

Start the 70-second watch while a K1 video call is already in chat. Keep speaking to Pikoo regularly. The audit needs at least 60 seconds with a single connection, increasing local frames, uploaded samples and actual peer submissions. It reports median local FPS. Verify recognition separately by changing a simple shape and asking an open question, without suggesting the answer.

During a separate frame-age test, keep permission unchanged. Repeated 820 ms frames should still reach the peer queue. Three consecutive 1,300 ms frames should clear the sharing indicator, keep preview and microphone active and increment `rtc_stale_runs` once. Verify the next fresh submission restores sharing without a new connection. Use a different object to check the new view. Exclude the intentional outage from the continuous delivery test.

Use separate runs for the following tests.

1. Test speech in the first 1.5 seconds and during the hello. A brief click before the request should only delay it. Verify the first syllable, the answer and any tool receipt. In silence check at most one hello and a goodbye about 20 seconds from mic activation. Moving video should not keep a quiet call alive.
2. Talk while tapping K2 and holding it for a full second in separate trials. Check `rtc_permitted`, `rtc_sharing` and rising `rtc_frames`. Only a tap may save one displayed image. K3 must have no effect until a fresh tap in standby. Hang up with K1 and verify both mic and lens stop.
3. Stress the mic queue, processor and link. Reduce video before audio. Confirm only one automatic recovery after five healthy seconds following a shared view. Never recover after a hang-up. Compare `rtc_started`, `rtc_closed`, `rtc_mic` and `rtc_silence`. Missing close acknowledgements leave usage uncertain.
4. Compare voice-only and video on the same hardware, subject, network and gain. Record preview median, low percentile and longest stall, frame age and audio gaps. Target 15 local FPS, zero avoidable audio underruns or allocation failures, at least 40 KiB internal free, key feedback P99 within 150 ms and local stop P99 within 100 ms. Recheck audio gaps over 163 ms. These are targets, not measured results.
5. In standby tap K3. Browse old and new pictures offline. Swap cards, cancel and confirm on new pages. Without K2 there should be zero new photos. Two taps in a uniquely identified activity can add two links and zero extra episodes. Use disposable copies for deletion tests.
6. With a steady backlog, sample `audio stats` across several 30-second ring wraps. The PCM pool should settle near the peak backlog. Compare `heap status` before, during and after repeated K2 saves. Record the boot low water separately from the lowest sample during a call. Check both the size of the largest free DMA block and the allocation failure counters.

Measure the camera, LCD and outgoing video separately. For each uninterrupted sharing interval, divide changes in `camera_preview_frames`, `camera_display_frames` and `rtc_frames` by elapsed device time. Report any automatic pause and its duration, even if sharing resumes. A 15 FPS viewfinder uses a separate, lower-rate video stream.

Include a finely textured background and change both shape and color several times during a call. Match the replies to each change. The 128 × 96 encoder targets 20 kbit/s at one sample per second. Actual frame sizes vary. Check `rtc_video_slow` separately from `rtc_video_errors`. The `camera-chat` audit flags five seconds of unchanged submission counts even if the LCD is still updating. Sample every one to two seconds.

For a transport test, record `network stats` before hanging up and again once the transport has closed. Compare the device's expired frames, sent packets, and video receiver reports separately. The stability tool checks video feedback when present. It flags sender sequence gaps, reported loss or retransmission requests, counter resets, and ten seconds without evidence of receiver progress. The last report can lag the last frame. A missing report leaves delivery unknown. The receiver's highest sequence does not establish that every picture was decoded or understood. Older captures only establish sender progress.

The video encoder uses a private 224 × 168 RGB565 copy, a 128 × 96 I420 input and a 32 KiB output buffer (126,464 bytes total). Audio-only sessions skip these three allocations. The encoder, network stack and camera buffers have additional costs. Inject a failure at each allocation in the host tests. Check that earlier blocks are released and that an independent microphone session can continue.

### Checking an interruption

Keep the camera active. Ask two questions that differ only in the first word, once during the hello and once after it. Compare the input transcript and answer independently. Check that `rtc_opening_pending_ms` returns to zero during a quiet pause. Hang up during the hold and verify a new call receives no previous speech. Compare `supply_gaps`, `local_gaps` and `i2s_errors` before and after each call.

Use the same short, synthetic questions at a fixed distance and speaker level. Test just after the microphone opens, across the first audible syllable of the greeting, and on a later turn. Repeat with another voice. Contrast an initial fricative with a soft vowel, such as “三加二” and “五加二”. Check both the first word and the result. Do not use real family conversations as fixtures.

Run a silent control through the hello and automatic farewell. In another call speak before the hello, then leave the microphone active during the first regular answer. Check whether the answer returns as a new user turn. Test an actual interruption separately so suppressing all input during playback cannot pass.

Start a short question about a quarter of a second into an ordinary reply. Repeat the same recording after the speaker has gone quiet. Include a louder reply with **no** interruption to check for accidental volume dips from speaker distortion. Compare both with a known digital input at the encoder in a local test build. Keep the codec, proxy, service and relative start time the same. This control bypasses the microphone, room and echo processing. It does not isolate the model from network timing.

Use a separate prompt where the answer to one question also occurs in a wrong question. For example, the word “five” can be present in a misheard “five minus four” even when the original was “nine minus four”. Check the operands, operation and final answer together. Report the number of questions tested, any interrupted turns and the handling of ambiguous replies.

1. Check the changes in `rx_overruns` and `mic_starvations` in `audio stats`. These measure lost capture buffers and missed active sender ticks. Startup alignment and intentional holds are excluded from the latter.
2. Sample `network stats` during the call. Align the peer's audio reports with the **transmitted** question, allowing for any opening hold and the return trip. Missing feedback leaves packet loss unknown. A clean report still cannot rule out late playout or damaged speech before encoding.
3. If the first word alone changes, compare the identical test input with and without the device speaker in the signal path. Score the recognized first word, answer, playback continuity and video continuity separately. A correct answer alone can come from context.

The proxy writer keeps the same pending bytes through a short readiness timeout. It waits in slices of up to 25 ms with a total budget of 600 ms per write and checks for cancellation between waits. A write that takes at least 40 ms slows remote video sampling for 2.1 seconds. The USB media log reports timed-out slices in `write_waits`, successful writes after a wait in `write_recovered`, and the longest write in `write_peak_ms`. A hard error or exhausted budget ends that stream. Verify that partial writes never duplicate or skip any bytes.

If video pauses, check `session trace`. A value of `-3` for `rtc_pressure` indicates scheduling pressure. The preceding `rtc_idle_missed` value identifies the missing idle pulses (1 for core 0, 2 for core 1, 3 for both, 0 if a hook could not be installed). Test with simultaneous background HTTPS traffic. The video build lets the scheduler run that worker on either core. During a request, recent idle activity on both cores can raise it one level above idle. All audio tasks retain higher priority. After 480 ms without an idle pulse on either core it returns to idle priority.

During background HTTP, remote picture sampling slows to one frame every 2 seconds. The local viewfinder and microphone keep their own cadence. The two TLS handshakes for a fresh proxied background connection share a setup budget of up to 24 seconds, capped by the remaining request deadline. Short requests retain their earlier deadlines. Check connection success, request completion and media continuity separately.

Audio queues take precedence. Three queued microphone packets or four pending speaker packets defer new video encoding and submission immediately. A brief backlog can drain with the viewfinder still running. Three or four microphone packets persisting for 750 ms, or five microphone packets or eight speaker packets after 200 ms of pressure, trigger voice-only mode. The normal immediate limits are eight microphone packets or sixteen speaker packets. There is one exception for an observed proxy write stall within the last 760 ms. With at least five mic packets and fewer than eight speaker packets, keep preview running with new video paused while the mic queue drains. Fall back at 640 ms of sustained pressure or sixteen mic packets. Test thirteen consecutive 25 ms stalls, cancellation, a prolonged block and downstream pressure separately. Check `rtc_mic_queue`, `rtc_speaker_queue` and `rtc_pressure` (−8 for uplink, −9 for downlink). Verify that `rtc_tx` and `rtc_silence` advance while opening audio accumulates. Silence alone does not establish microphone progress.

### Checking video under audio pressure

Compare the highest received audio sequence with the last sent sequence. A difference of 40 packets spans 800 ms of microphone audio. The report itself spends time in transit, so that difference alone cannot tell you the one-way delay. At this threshold the sender spaces new video samples two seconds apart for 2.1 seconds after the last high reading. Check that the normal interval returns without a new call. An individual missing report does not trigger this policy.

When core 1 misses idle pulses for 1.1 seconds, video sampling also slows and display work yields briefly. Check that the speaker drains and microphone timestamps still advance by 160 samples per packet. A prolonged stall retains the existing protective fallback. Test ordinary speech again after recovery, then hang up with K1. No recovery may restart a closed call.

## Power acceptance

Run `button check` before enabling services. Test 100 holds per key, boot while held, simultaneous keys and missed samples. Exercise 500 standby transitions. Check backlight sleep both with and without USB and measure battery current externally.

### Audio Board Wi-Fi acceptance

In standby use `status` to check `wifi_saved` and `wifi_radio`. Follow [phone setup](configuration.md#wifi-setup) on two phone platforms. Check a wrong password, manual exit, three idle minutes, a second network and a power cycle. Fill the list with 10 test networks and reconnect to the last entry. Cancel adding an eleventh and check that the order stays intact. Add it successfully and reboot. Only the original ninth entry should be gone. Updating a password or failing verification must keep all other networks. Verify `wifi_setup` and `wifi_radio` turn off after exit. Take the preferred network out of range and hold K1 to measure total connection time on the alternative. With all known networks absent there must be no automatic hotspot. Calls can cost money. Keep real names, credentials and QR codes out of logs.

## Call and snapshot comparison

**Before testing**, keep a verified Flash image, a native family export and a separate copy of the card. Capture the old baseline before migration. An older app cannot open a v4 database. Use non-private numbered cards. A call sends speech and sampled images to Live and can incur charges. Configure SD access before the call.

| Run | Expected profile | Action |
| --- | --- | --- |
| A · baseline | `pikoo-k3-live-v1` | Hold K3 on the old firmware. No stills. |
| B · standard | `pikoo-k1-live-v2` | Hold K1. Check 224 × 168 on the camera. |
| C · experiment | `pikoo-k1-qvga-v2` | Hold K1. Verify 320 × 240. A fallback in B does not qualify. |

To build C separately, use a distinct `PIKOO_BUILD_DIR`. Keep B for normal use.

```sh
bash tools/build-device.sh --board waveshare-audio-v1.1 --preview-qvga
```

For each profile, collect at least three two-minute calls with the same board, volume, network, lighting and distance. Start the read-only watcher **after** chat, microphone upload and outbound video are active. Keep talking until it stops. Use one new private output path per run. Substitute `reference.jsonl` or `qvga.jsonl` for the other profiles. Each audit below takes its own recording.

```sh
python tools/stability.py watch --port PORT --setup both --seconds 130 --out moments.jsonl
python tools/stability.py audit camera-moments moments.jsonl
python tools/stability.py audit camera-reference reference.jsonl
python tools/stability.py audit camera-qvga qvga.jsonl
```

- During B and C save at least two numbered pictures with separate K2 taps. Allow each write to finish. The audit checks the profile, effective dimensions, continuous counters and confirmed saves. For a separate no-save run use `camera-chat` on B. Separately, press K2 four times about 250 ms apart. Use a changing numbered target. Let the writes drain and repeat five times. Check for exactly 20 distinct receipts with matching press frames. Test a slow card, a full queue, hang-up with writes pending, and a forced fallback. A rejected tap must never reappear as a later photo. Compare each reopened file to the image visible on press. Verify K2 holds and all in-call K3 gestures leave video running.
- Interrupt the greeting, ask short questions, move the camera and change symbols without naming them. Count correct and stale answers. Try silence and manual hangup in separate runs. Transport counters alone cannot prove visual understanding or sound quality.
- Target 15 FPS by completed distinct frames. Allow at most a 10% median loss for B versus A and C versus both A and B. Compare P95 gaps and longest stalls, audio interruptions, internal and DMA headroom, allocation failures and battery current with USB disconnected. Use at least 100 actions per latency measure. Target P99 ≤ 150 ms from hold threshold to feedback and ≤ 100 ms from manual stop to local microphone and speaker silence.
- Require zero unintended saves, cross-links, new DMA faults and resets. Retain B if speech regresses, evidence is incomplete or C yields no visible detail gain. A synthetic link test cannot establish these gates.

<a id="sample-check"></a>

## Separate skipped pictures from missing packets

1. In muted standby, run `video check`. It is local. Six pictures must complete, the sent and received packet and byte counts must agree, and the large frames must exercise fragmentation.
2. **These next tests send synthetic data to the configured Live service and can incur charges.** Run `video card 224` and `video card 320` separately. Each offers the same generated card nine times. Require at least four real submissions, all nine opportunities accounted for by `video_tx + skipped`, no local drops and one wire marker per submission. An undisturbed run normally submits four frames and skips five. Feedback can trigger additional sends. Check `ack`, `pattern`, `closed`, and compare receiver reports separately.
3. Run `video link` with changing textures. It still requires at least 14 submissions across the three rate tiers. Look for nonzero `fu_parts` and no sequence gaps. If the last receiver report lags, record the gap as unconfirmed. The mute guard keeps the physical speaker and microphone off in these tests.
4. After the connection closes, check [usage and timing](usb.md#live-receipts), `audio stats`, `heap status` and `power status`. The next session must start without old duration or picture state. These tests do not establish lens orientation, loudness, speech accuracy or physical battery life.

The fixed [compressed receive queue](../firmware/core/include/pikoo_pcmu_inbox.hpp) holds up to 48 packets with 960 bytes each at 16 kHz output or 640 at 24 kHz. It reserves under 46 KiB in PSRAM, plus a consumer scratch packet and 1,920 samples. The separate playback pool and encoder workspace have their own budgets. Check `rtc_rx_peak`, `rtc_rx_full` and `decode_errors` under load.
