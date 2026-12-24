# Audio Board diagnostics and hardware acceptance

**English** | [简体中文](stability.zh-CN.md) · [Controls](audio-board.md) · [Maintenance](firmware.md) · [Documentation](README.md)

For `waveshare-audio-v1.1` with `camera_companion`. The wake detector retains its single model, three-frame mean and `679/768` threshold. Check the actual board, power source and enclosure before interpreting a field report.

## Unexpected calls and missing greetings

Note the time, power source and sounds. Keep power connected. Before waking again, use the two read-only commands below with the actual port. If the project monitor is open, read the receipts in its window.

```sh
python tools/device.py diagnose --port PORT --command status
python tools/device.py diagnose --port PORT --command 'session trace'
```

`PIKOO_EXTENSIONS` reports current state and the latest session. Each `PIKOO_SESSION` line is one of up to 64 events held in RAM since boot. Events contain fixed labels, millisecond timestamps and numeric values. They exclude audio, images, conversation text, endpoints and credentials. Keep raw serial logs, family exports and full Flash backups private.

### How to interpret a trace

These invented excerpts illustrate a K1 wake. The request went out, but no voiced greeting arrived before the deadline. A `file_read` wake follows a confirmed library read. Both the source of unexpected calls in a quiet home and the cause of disconnection with missing modules still need board evidence.

```text
PIKOO_EXTENSIONS {"boot_id":17,"session_id":3,"wake_source":"K1","last_session_phase":"greeting","last_disconnect_reason":"greeting_timeout","greeting_requested":true,"greeting_audio_received":false}
PIKOO_SESSION {"boot":17,"session":3,"ms":82130,"event":"K1","value":1000}
```

Collect the trace before muting for [memory and card diagnostics](usb.md). Mute changes session state.

| Observation | What to check |
|---|---|
| Changed `boot_id` | Check `reset_reason`. Every reset starts in standby. Expect `boot_auto_allowed=false`. |
| New `session_id` | Read `wake_source` for `K1`, `USB`, optional `keyword`, `photo_resume` or `file_read`. `power_on` warrants a firmware check. |
| `keyword` | Check the actual three-frame `wake_score_at_trigger` and normalized block `wake_audio_rms`. RMS measures digital signal level. Check `wake_errors`, `audio_rx_errors` and recent local sounds. |
| `K1` | Check `button_duration_ms` ≥ 1000 and `key_bus_error`. Three keys share one register. Read errors and gaps over 100 ms require release. |
| A connection cue | Live reported session startup. Inspect `last_session_phase` and `last_disconnect_reason`. The first termination reason survives cleanup until the next call. |
| No greeting | Check `wake_source` first. Standalone photo narration skips the greeting. For ordinary calls `greeting_requested` means a successful control write and `greeting_audio_received` means voiced audio. Audio arriving during the cue avoids a duplicate request, so false / true is possible. |
| A connection lingers at the proxy | Check `live_open` and `vision_stage` separately. The Audio Board stops real mic upload and gates the send queue first. On a connected socket it allows up to 400 ms for WebSocket close, interrupts blocking I/O and, if the network is still ready, leaves TCP another 120 ms. [Wi-Fi can stay on for an outstanding image request](../firmware/platform/esp32/main/round_lifecycle.inc). Check remote closure at the proxy. |
| TLS errors with peripherals attached | Compare `dma_free` and `dma_largest` (bytes) during connection. A rise in the per-boot `dma_alloc_failures` counter indicates a failed DMA allocation. Correlate it with the component log and session phase before assigning a cause. A CONNECT 200 only covers the proxy handshake. |
| Resource failure | `session_progress` checks recent loop progress. Decode `task_failures` with the [bit map](../firmware/platform/esp32/main/task_health.hpp). For `memory_mode=session_only`, see [family recovery](context-memory.md). |

The trace resets on reboot. NVS retains the unstable-start counter and one first-fault summary per failing boot. `previous_boot_fault` may predate the last boot. Thirty stable seconds clear the counter. This journal never authorizes a call.

## Finding the first failure

| Signal | Stage |
|---|---|
| `wifi_unavailable`, `wifi_lost`, `clock_timeout`, `connect_timeout` | The board allows 20 seconds from dial to Live readiness. Check Wi-Fi, time sync, proxy, TLS and the active transport. For `clock_timeout`, check DNS and outbound UDP 123 before investigating the media connection. |
| `live_start_timeout`, `start_send_failed` | WebSocket opened. Check `start_sent` (local send completed), `first_live_message` (first complete text frame sequence) and `live_started` (valid startup acknowledgement). Only the last confirms Live readiness. |
| `dns_error`, `tcp_error`, `socket_error`, `proxy_error`, `tls_timeout` | Inspect the numeric event before the failure. The trace distinguishes name lookup, TCP, socket wait, proxy negotiation and TLS handshake. A proxy HTTP 200 only confirms that the tunnel opened. |
| `authentication`, `rate_limit`, `tls_error`, `websocket_error`, `remote_close`, `live_protocol` | Check credentials, throttling, TLS, transport, remote termination or service events respectively. Zero for `ws_close_code` means no close code was observed. |
| `cue_failed`, `cue_timeout`, `speaker_prepare`, `speaker_write` | The cue has 3 seconds of its own. Compare `audio_tx_errors`. A partial cue can be audible before a failure. |
| `greeting_enqueue_failed`, `greeting_send_failed` | Check the local queue or the transport write respectively. |
| `greeting_timeout`, `greeting_drain_timeout`, `early_audio_full` | Allow 10 seconds for voiced audio, then 10 seconds from the first voiced audio to drain. A bounded queue can hold up to about 2 seconds of early audio. |
| `microphone_start`, `microphone_read`, `queue_overflow`, `*_stall` | Check input errors, queue number and task progress. Verify recovery with a new deliberate wake. |
| `standby`, `muted`, `K1_exit` | Normal return, mute or manual end. Holding K1 also cancels connection. |

Greeting failure keeps the microphone closed and returns to standby with brief audio and amber feedback if available. No retry loop. A 500 ms guard protects optional wake after local prompts. [Timing](conversation-lifecycle.md)

The Audio Board starts SNTP after verifying the station address. It queries `time.cloudflare.com` directly. If the clock is still invalid after 2.1 seconds with the standard build settings, it switches once to `ntp.aliyun.com`. These services see the source IP of a time request. No audio, images, Wi-Fi credentials or model keys are included. Phone setup and offline standby do not start SNTP. The same 20-second call deadline and TLS certificate checks still apply.

## Optional hardware

`display_health` and `camera_health` use `not_probed`, `ready`, `missing`, `fault`, `disabled` and `recovering`. Presence is a boolean only for ready or missing, otherwise null. The camera is probed on demand. A worker alone cannot establish that a sensor is present.

For SKU 30499 require module acknowledgement, successful transfer, backlight and the same fully rendered photo at each step. After 600 ms start a fresh tap on ✓ or a new K3 press. A missing screen blocks upload and saving. Never treat a touch error as release.

## Physical runs

Close other serial programs. Use the same full candidate build for all combinations. Record the revision, enclosure and power arrangement. Remove all power including USB before changing modules. Verify the provider and volume in a test environment first.

```sh
python tools/stability.py watch --port PORT --setup both --seconds 259220 --out quiet.jsonl
python tools/stability.py audit quiet quiet.jsonl
python tools/stability.py watch --port PORT --setup both --seconds 120 --out wake-test.jsonl
python tools/stability.py audit wake-test wake-test.jsonl
python tools/stability.py watch --port PORT --setup both --seconds 10800 --out cycles.jsonl
python tools/stability.py audit cycles cycles.jsonl
python tools/stability.py watch --port PORT --setup both --seconds 3600 --out both.jsonl
python tools/stability.py audit matrix both.jsonl screen.jsonl camera.jsonl neither.jsonl
```

Use each pair separately. Times are examples. The collector sends only `status` about every 2 seconds, saving allowlisted fields to a new private file. Record physical configurations manually. Check `errors` for missing evidence.

1. **Quiet standby** · Use unmuted standby with wake off, camera closed and `microphone_mode=off`. Both clocks must span 72 hours. Reject any inference, hit, network, audio, call or upload increase, reset or gap over 10 seconds. Repeat the power measurement without USB.
2. **Local wake isolation** · In muted standby send `extension wake on`, `wake test on`, then `unmute`. Verify `wake_test=true`, local inference and at least one hit. Require zero calls, ringback and uploads. Finish within five minutes with `mute`, `wake test off`, `extension wake default` and `unmute`.
3. **Repeated calls** · From standby, complete 200 wake, greeting, conversation and standby cycles within one boot. Keep chat and standby long enough to sample both. Check for delayed or stale sound by ear.
4. **Hardware matrix** · For `both`, `screen`, `camera` and `neither` record ten K1, USB and explicitly enabled keyword sessions each. Separately verify ten cold starts with no calls per setup.
5. **Fault runs** · In a controlled environment withhold the greeting, delay first audio or disconnect. Verify feedback, zero real `uploaded_samples` increase and return to standby. Also check input/output faults, touch failure, missing SD, K1 without a model and repeated short starts. Record household false wakes separately from adult and child wake success, using times and counts only. Check rendered images and audibility manually.

[Host tests](development.md) cover deterministic simulations. Physical sign-off requires device observations. Real connections may incur provider charges.

### Check idle farewell on Audio Board

Test with the camera closed, in preview, in review and on an answer. After speech and tasks finish, expect `farewell` at 20 quiet seconds and standby within another 10. Confirmed vision and narration defer the timer. Ensure the picture survives voice exit.

With wake ready, listen for “Hi, Pikoo”. Otherwise expect a reminder to hold the first button. Hold K1 to hang up directly and confirm that no further call starts.

## Camera and voice on the same board

**Device tests are separate from virtual-clock tests.** Use non-private material. Voice and confirmed analysis can incur charges and transmit audio or a photo. The collector only sends `status`. Start each log separately once its target state is steady. Use a fresh output path per run.

```sh
python tools/stability.py watch --port PORT --setup both --seconds 1820 --out preview.jsonl
python tools/stability.py audit preview preview.jsonl
python tools/stability.py watch --port PORT --setup both --seconds 1820 --out review.jsonl
python tools/stability.py audit review review.jsonl
python tools/stability.py watch --port PORT --setup both --seconds 1800 --out camera-chat.jsonl
python tools/stability.py audit camera-chat camera-chat.jsonl
```

### Read the audit before judging the result

The [collector](../tools/stability.py) requests a sample every two seconds. Check `passed` and `errors`. Missing fields, gaps over ten seconds, a reboot or failed tasks invalidate the run. Use a fresh log after correcting the cause.

| Audit | Required evidence | Check in person |
|---|---|---|
| `preview` | At least 30 minutes on both clocks, radio off, display frame count advancing | Continuous motion on screen, no freeze or wake |
| `review` | At least 30 minutes on both clocks with radio off. Require a constant positive `review_version`, `review_rendered=true` and unchanged shot count. Start with `confirmation_ready=true`. After dimming require `screen_dim=true` and `confirmation_ready=false`. | Leave the same photo untouched. It should dim after 30 seconds. Test the first wake-only tap separately. |
| `camera-chat` | At least 100 additional `camera_photos`, same active call, rising `uploaded_samples` and unchanged connection, preconnect and error counters | Listen in both directions and check the mic indicator |

Start sampling with a lit review at least 600 ms after complete rendering. Leave it untouched, with at most 10 seconds between samples. A `quiet` log needs audio, camera, photo stage and active transport evidence. With a panel present, sleep, visibility, low hold, backlight level and error counts are required too. Missing evidence fails acceptance. Keep `body-soak.py` for legacy diagnostics only.

### Compare two builds on one board

1. Use the same board, lighting, exposure and scene. With no call, time K2 to the first visible frame on both builds. Also record `camera_first_frame_ms` where available. The audit computes `median_fps` from changes in `camera_display_frames` divided by elapsed device time. Compare equal sampling windows. Require at least 90% of the reference median. If the reference times out or lacks counters, compare identical short runs using an independent frame count and report the method. Keep the full 30-minute checks for the candidate. In both local modes, require zero new Live attempts, confirmations and uploaded samples.
2. Use K3 for 100 shots during one call. Retake by touch. Keep speaking so the independent timer stays active. Check mic and playback, queue errors, frame rate and reconnects. Then stop speaking in preview to verify the 20-second farewell.
3. With a test image, confirm vision while asking an unrelated question. Repeat from standby with Live faster and slower than vision. Check `active_transports`, `vision_reuse`, `vision_preconnects`, `vision_result_ms` and `vision_audio_ms`. Use `session trace` to distinguish `vision_accepted`, first audio and `vision_drained`. In standalone mode `uploaded_samples` must not advance before drain. Hold K1 during analysis. Voice must stop and the picture must stay visible, even if a result arrives later. Check for zero automatic redials. In a separate call, keep narration playing past 15 seconds from submission. Verify the call survives and the mic opens after drain. Ask two follow-ups and check audible replies and sample deltas. Restart with K1 on the same answer and verify a single text context enqueue with no new image confirmation.
4. Cancel and retake 100 times. Check `vision_cancelled` and `vision_stale` and listen for any old answer. Disconnect Live independently, test failed vision with a working call and verify fresh consent on every retry. With a 256 KiB JPEG and concurrent reasoning, record `internal_min`, `internal_largest`, `psram_peak`, `vision_stack_free` and `http_deferred`. Compare voice and image latency with the baseline. No resets, stalls or unconfirmed uploads are acceptable.

Use retake in the 100-shot call test. You can run it without submitting a single image. Keep online analysis trials separate. Before testing, agree on the number of uploads and use a non-sensitive subject. **Cancellation cannot retract bytes already sent.** [Follow delivery events](usb.md#camera-and-voice-diagnostics) · [Silent host checks](development.md#silent-camera-and-voice-checks)

Sampling cannot certify what was heard or exclude brief events between polls. Review the trace and the actual screen and audio as well. [Controls](camera.md) · [Worker boundaries](architecture.md)

## Power acceptance

Run `button check` before enabling services. Tap K1, K2 and K3 separately. Check the physical labels, release and chords. Repeat 100 open/close cycles for each long key and 100 shot/confirmation pairs. Include an early K3 press, a press across page changes and a held key at reset. Expect no accidental upload. Check feedback within 150 ms of the one-second threshold.

Compare the same assembly, battery voltage, card and settings on `bdd51e5` and the candidate. Use an external current meter on the battery path with USB detached. Log mean, peak, elapsed time and wake configuration. Below 10 mA is a standby target. Require 500 real sleep/resume cycles, stable memory and 72 hours without unexpected calls, resets or stalled workers. Check USB reconnection, panel recovery, audio continuity and median preview FPS within 10% of baseline. USB counters and virtual time tests cannot certify battery current or endurance.

### Audio Board Wi-Fi acceptance

In standby use `status` to check `wifi_saved` and `wifi_radio`. Follow [phone setup](configuration.md#wifi-setup) on two phone platforms. Check a wrong password, manual exit, three idle minutes, a second network and a power cycle. Fill the list with 10 test networks and reconnect to the last entry. Cancel adding an eleventh and check that the order stays intact. Add it successfully and reboot. Only the original ninth entry should be gone. Updating a password or failing verification must keep all other networks. Verify `wifi_setup` and `wifi_radio` turn off after exit. Take the preferred network out of range and hold K1 to measure total connection time on the alternative. With all known networks absent there must be no automatic hotspot. Calls can cost money. Keep real names, credentials and QR codes out of logs.

### Shutter and photo memory acceptance

In muted standby run `touch calibrate` for five targets. Use `touch trace` for corners, shutter, checkmark, background and swipes. Use a nonsensitive subject and test card. After 30 seconds verify that the first tap or K3 only restores brightness. Confirm analysis only when provider charges are acceptable. Verify that sliding off ✓ cancels, a mixed K3 and touch gesture never sends, and a single valid confirmation submits once. Measure preview rate, brightness and battery current. Change cards and fill one. Check the green check and gold star independently. After reboot ask about an old photo, switch to an unrecognized one and check for stale details. Test all three removal scopes, previous backups and bad seals.

## Acceptance under load

Use the same Audio Board, test picture, provider settings, network and card for `1f90580` and the candidate. Preserve both application images. Never use family media in fault injection. The host tests in `tools/check.sh` simulate delayed receipts, interrupted SQLite writes, panel stalls, stale frames, signed file removal and Wi-Fi promotion failure. A simulated camera cycle checks frame ownership. Actual DMA, power and speaker timing need the board.

1. Start from battery standby, check for zero spontaneous connections and capture, then connect USB for [read-only counters](usb.md). Record `heap status` and `tasks status` at rest and during simultaneous Live, image upload and foreground reasoning. Compare the same internal 8-bit capability mask across runs. Initial free-memory targets are 95 KiB idle and 40 KiB under load.
2. With paid service use approved, test 20 confirmed shots in one call alongside a new to-do and forgetting an unrelated fact. A cancelled or unconfirmed image must never be sent. After hangup let `storage stats` drain, verify all expected records and run `memory check --deep` in maintenance. Check the card separately. Repeat on an empty test card and with no card.
3. Collect `perf status`, `camera stats` and `audio stats`. Aim for Session P99 ≤ 20 ms, feedback within 150 ms P99 after a long press and local sound and capture stopped within 100 ms P99. Measure physical effects separately. Check for zero gaps with audio available and no Flash waits in Session. Target 15 FPS median with at most 10% loss. Split model and handshake P50/P95 using `network stats` across fresh and reused requests.
4. Test K2 recovery, physical sleep and wake 500 times, phone provisioning and Wi-Fi roaming with an unavailable NVS write. Finish a 72-hour run without unplanned calls, reboots or ongoing heap decline. Compare unplugged battery current separately. A successful build cannot qualify any of these physical checks.
