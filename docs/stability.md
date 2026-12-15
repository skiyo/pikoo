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

These invented excerpts illustrate a K2 wake. The request went out, but no voiced greeting arrived before the deadline. A `file_read` wake follows a confirmed library read. Both the source of unexpected calls in a quiet home and the cause of disconnection with missing modules still need board evidence.

```text
PIKOO_EXTENSIONS {"boot_id":17,"session_id":3,"wake_source":"K2","last_session_phase":"greeting","last_disconnect_reason":"greeting_timeout","greeting_requested":true,"greeting_audio_received":false}
PIKOO_SESSION {"boot":17,"session":3,"ms":82130,"event":"K2","value":140}
```

Collect the trace before muting for [memory and card diagnostics](usb.md). Mute changes session state.

| Observation | What to check |
|---|---|
| A different `boot_id` | Check the ESP-IDF `reset_reason` and `boot_auto_allowed`. Only `ESP_RST_POWERON` qualifies for automatic dialing. A reset code cannot identify a faulty battery or switch. |
| New `session_id` on the same boot | Read `wake_source` for `power_on`, `keyword`, `K2`, `USB`, `photo_resume` or `file_read`. A confirmed standalone analysis can start voice. Shooting during chat reuses Live. |
| `keyword` | Check the actual three-frame `wake_score_at_trigger` and normalized block `wake_audio_rms`. RMS measures digital signal level. Check `wake_errors`, `audio_rx_errors` and recent local sounds. |
| `K2` | Compare `button_duration_ms` with `key_bus_error`. Both keys use one register read. A failed sample or gap over 100 ms requires a fresh release. |
| A connection cue | Live reported session startup. Inspect `last_session_phase` and `last_disconnect_reason`. The first termination reason survives cleanup until the next call. |
| No greeting | Check `wake_source` first. Standalone photo narration skips the greeting. For ordinary calls `greeting_requested` means a successful control write and `greeting_audio_received` means voiced audio. Audio arriving during the cue avoids a duplicate request, so false / true is possible. |
| A connection lingers at the proxy | Check `live_open` and `vision_stage` separately. The Audio Board stops real mic upload and gates the send queue first. On a connected socket it allows up to 400 ms for WebSocket close, interrupts blocking I/O and, if the network is still ready, leaves TCP another 120 ms. [Wi-Fi can stay on for an outstanding image request](../firmware/platform/esp32/main/round_lifecycle.inc). Check remote closure at the proxy. |
| TLS errors with peripherals attached | Compare `dma_free` and `dma_largest` (bytes) during connection. A rise in the per-boot `dma_alloc_failures` counter indicates a failed DMA allocation. Correlate it with the component log and session phase before assigning a cause. A CONNECT 200 only covers the proxy handshake. |
| Resource failure | `session_progress` checks recent loop progress. Decode `task_failures` with the [bit map](../firmware/platform/esp32/main/task_health.hpp). For `memory_mode=session_only`, see [family recovery](context-memory.md). |

Pair the boot and session IDs. The ring resets on reboot. NVS holds an unstable-start counter and one first-fault summary per failing boot. `previous_boot_fault` can predate the previous boot. After three consecutive starts that never reach 30 seconds of stable operation, the next boot enters standby with manual and keyword wake still available. A counter write failure also suppresses automatic dialing. Software, watchdog and brownout resets default to standby.

## Finding the first failure

| Signal | Stage |
|---|---|
| `wifi_unavailable`, `wifi_lost`, `clock_timeout`, `connect_timeout` | The board allows 20 seconds from dial to Live readiness. Check Wi-Fi, time sync, proxy, TLS and WebSocket progress. |
| `live_start_timeout`, `start_send_failed` | WebSocket opened. Check `start_sent` (local send completed), `first_live_message` (first complete text frame sequence) and `live_started` (valid startup acknowledgement). Only the last confirms Live readiness. |
| `dns_error`, `tcp_error`, `socket_error`, `proxy_error`, `tls_timeout` | Inspect the numeric event before the failure. The trace distinguishes name lookup, TCP, socket wait, proxy negotiation and TLS handshake. A proxy HTTP 200 only confirms that the tunnel opened. |
| `authentication`, `rate_limit`, `tls_error`, `websocket_error`, `remote_close`, `live_protocol` | Check credentials, throttling, TLS, transport, remote termination or service events respectively. Zero for `ws_close_code` means no close code was observed. |
| `cue_failed`, `cue_timeout`, `speaker_prepare`, `speaker_write` | The cue has 3 seconds of its own. Compare `audio_tx_errors`. A partial cue can be audible before a failure. |
| `greeting_enqueue_failed`, `greeting_send_failed` | Check the local queue or the transport write respectively. |
| `greeting_timeout`, `greeting_drain_timeout`, `early_audio_full` | Allow 10 seconds for voiced audio, then 10 seconds from the first voiced audio to drain. A bounded queue can hold up to about 2 seconds of early audio. |
| `microphone_start`, `microphone_read`, `queue_overflow`, `*_stall` | Check input errors, queue number and task progress. Verify recovery with a new deliberate wake. |
| `standby`, `muted`, `K2_exit`, `K2_cancel` | Normal return, mute, long press or cancellation. Pressing K2 before any greeting audio cancels connection. |

On greeting failure the microphone stays off. The board disconnects, tries a brief nonverbal tone with amber feedback and waits for a new wake. A failed speaker may also silence the tone. With the camera closed, after 20 seconds of inactivity and settled tasks, farewell has up to 10 seconds. Wake resumes after a 500 ms guard following local prompts. [Lifecycle](conversation-lifecycle.md)

## Optional hardware

`display_health` and `camera_health` use `not_probed`, `ready`, `missing`, `fault`, `disabled` and `recovering`. Presence is a boolean only for ready or missing, otherwise null. The camera is probed on demand. A worker alone cannot establish that a sensor is present.

On SKU 30499, an I²C acknowledgment from the same module's AXS5106L helps check presence. Sending also checks backlight, transfer health, current photo revision, complete render, 600 ms of review, fresh physical confirmation and another module check. Touch errors require a new release. K1 remains usable if touch data fails while the module responds. Unconfirmed modules block sending. One-way SPI cannot detect every black panel, cable or backlight fault. Cancel if the image cannot be reviewed. After a 120 ms DMA timeout, allow 250 ms for late completion, then redraw from the first row on successful completion or isolate the buffer and stop refreshing until reboot.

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

1. **Quiet standby** · Start in unmuted local wake. Both clocks must span 72 hours. No increase in wake hits, connections, ringback or uploads. A gap over 10 seconds, a restart or stalled inference fails the run. Repeat on the actual battery setup because USB affects power.
2. **Local wake isolation** · Send `mute`, wait for muted standby, then send `wake test on` and `unmute`. Check `wake_test=true`. After the first sample speak the phrase. Require at least one hit without Wi-Fi, Live, ringback or uploads. Finish before the 5-minute expiry, then send `mute`, `wake test off` and `unmute`.
3. **Repeated calls** · From standby, complete 200 wake, greeting, conversation and standby cycles within one boot. Keep chat and standby long enough to sample both. Check for delayed or stale sound by ear.
4. **Hardware matrix** · Use `both`, `screen`, `camera` and `neither` for both modules, display only, camera only and neither. Run 10 cold boots, 10 K2 wakes and 10 keyword wakes per setup. Start logging before boot and allow over 30 seconds per boot. Only unique chats with greeting audio and active Live input count. A camera may still be unprobed. Verify the physical setup. Without a screen try K1 separately and require zero `camera_confirmed_requests`.
5. **Fault runs** · In a controlled environment withhold the greeting, delay first audio or disconnect. Verify feedback, zero real `uploaded_samples` increase and return to standby. Also check input/output faults, touch failure, missing SD, K2 without a model and repeated short starts. Record household false wakes separately from adult and child wake success, using times and counts only. Check rendered images and audibility manually.

[Host tests](development.md) cover deterministic simulations. Physical sign-off requires device observations. Real connections may incur provider charges.

### Check idle farewell on Audio Board

Close the camera and let the reply finish. With no new speech or tasks, check that `interaction` enters `farewell` after 20 seconds. Allow up to three extra seconds for input classification. Check that `uploaded_samples` stops increasing, listen for one Live goodbye and verify `live_open` becomes false after drain. The farewell itself has a 10-second limit.

When wake is ready, listen for “Hi, Pikoo” and check that the speaker alone does not trigger a new call. Check for no reminder with wake disabled. In separate calls, press K2 briefly during the farewell to resume, then hold K2 to hang up directly.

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
| `review` | At least 30 minutes on both clocks, radio off, `confirmation_ready` true and shot count unchanged | The same reviewed image remains visible |
| `camera-chat` | At least 100 additional `camera_photos`, same active call, rising `uploaded_samples` and unchanged connection, preconnect and error counters | Listen in both directions and check the mic indicator |

### Compare two builds on one board

1. Use the same board, lighting, exposure and scene. With no call, time K1 to the first visible frame on both builds. Also record `camera_first_frame_ms` where available. The audit computes `median_fps` from changes in `camera_display_frames` divided by elapsed device time. Compare equal sampling windows. Require at least 90% of the reference median. If the reference times out or lacks counters, compare identical short runs using an independent frame count and report the method. Keep the full 30-minute checks for the candidate. In both local modes, require zero new Live attempts, confirmations and uploaded samples.
2. During one established call, log 100 successful captures with K1 and retake between shots. Stay connected for the entire log. Check that speech remains intelligible both ways and the microphone indicator stays visible. The audit checks sampled upload progress, unchanged connection counters, queue errors and playback gaps. Close the camera, wait silently and check the 20-second idle farewell separately.
3. With a test image, confirm vision while asking an unrelated question. Repeat from standby with Live faster and slower than vision. Check `active_transports`, `vision_reuse`, `vision_preconnects`, `vision_result_ms` and `vision_audio_ms`. Use `session trace` to distinguish `vision_accepted`, first audio and `vision_drained`. In standalone mode `uploaded_samples` must not advance before drain. Hold K2 during analysis and check for text only, without redial.  Keep narration playing past 15 seconds from submission. Verify the call survives and the mic opens after drain. Ask two follow-ups and check audible replies and sample deltas. Restart with K2 on the same answer and verify a single text context enqueue with no new image confirmation.
4. Cancel and retake 100 times. Check `vision_cancelled` and `vision_stale` and listen for any old answer. Disconnect Live independently, test failed vision with a working call and verify fresh consent on every retry. With a 256 KiB JPEG and concurrent reasoning, record `internal_min`, `internal_largest`, `psram_peak`, `vision_stack_free` and `http_deferred`. Compare voice and image latency with the baseline. No resets, stalls or unconfirmed uploads are acceptable.

Use retake in the 100-shot call test. You can run it without submitting a single image. Keep online analysis trials separate. Before testing, agree on the number of uploads and use a non-sensitive subject. **Cancellation cannot retract bytes already sent.** [Follow delivery events](usb.md#camera-and-voice-diagnostics) · [Silent host checks](development.md#silent-camera-and-voice-checks)

Sampling cannot certify what was heard or exclude brief events between polls. Review the trace and the actual screen and audio as well. [Controls](camera.md) · [Worker boundaries](architecture.md)
