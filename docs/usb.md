# USB command reference

**English** · [简体中文](usb.zh-CN.md) · [Documentation](README.md) · [Firmware](firmware.md) · [Data flow](../SECURITY.md)

> **Camera and microphone** — Point at a safe subject before holding K1 for one second. A standard Audio Board call can send speech and sampled images to Live and incur charges. Hold K1 again to end both. Tapping K2 saves a local photo when the card is enabled and authorized.

Use the repository root and replace `PORT` with one board's data port. One monitor owns a port at a time. A registered monitor queues requests. Check its output for the actual receipt. Sending a command alone does not establish success.

```sh
python -m serial.tools.list_ports
python tools/device.py diagnose --port PORT --command status
python tools/device.py diagnose --port PORT --command 'session trace'
```

Pass one line of up to 511 UTF-8 bytes to `--command`, or enter the line directly in the [raw console](firmware.md). Use the dedicated host tools for long transfers. The examples below are abbreviated, synthetic receipts. Keep logs, IDs, titles and contents private.

**Maintenance** means send `mute` first, which ends speech and clears working context. Wait for `muted=1`, `state=5` and `upload=0` in `status`. Commands are local unless the table names an online service. A missing receipt can mean a busy board, disabled plugin, missing build support or wrong state. Inspect state before retrying a write.

## State and speech

**A voice call or online text request may send data and incur charges.** Use local wake testing for isolated trials. `tone` is audible. A capture may include private audio.

| Command | Profile and condition | Effect and expected evidence |
|---|---|---|
| `status` | All | Read `diag: board=…` and `PIKOO_EXTENSIONS`. Compare boot, wake source and first failure. |
| `session trace` | All, especially Audio Board | Read up to 64 events since boot. Pair boot and session IDs. |
| `power status` | Audio Board | Local state, current CPU MHz, USB host, PM references and activity mask |
| `power stats` | Audio Board | Sleep count, cumulative sleep and awake ms, resume errors |
| `agent capabilities` · `agent state` | All, maintenance | Read `PIKOO_DEVICE`. Compare advertised actions with current readiness. |
| `mute` · `unmute` | Mute on all, unmute on configured voice boards | Stop capture or re-enable local listening. Recheck `muted` after each. |
| `wake` · `stop` · `end` | Voice boards | Audio Board requires physical K1 for a call and rejects USB wake. On DualEye wake can dial. Stop interrupts and end closes the session. |
| `wake test on` · `wake test off` | Wake enabled, maintenance, network idle | Arm before unmuting. Require `wake_test=1`. Exit before five-minute expiry following [test steps](stability.md). |
| `wake trace` · `wake capture` | Unmuted idle, wake enabled | Sensitive detector diagnostics. Use the [wake test tooling](../models/hi-pikoo/README.md) privately. |
| `agent ask TEXT` | All, maintenance with Wi-Fi build and LLM | Online request, may invoke authorized tools and writes. Wait for `PIKOO_AGENT_REPLY`. USB text cannot auto-save a work. |

```text
diag: board=waveshare-audio-v1.1 ... state=5 ... muted=1 upload=0
PIKOO_SESSION {"boot":17,"session":3,"ms":82130,"event":"K1.hold","value":1000}
```

## Camera and voice diagnostics

Compare `status` twice in the same call. Use `session trace` for the first failure and lens events. The following excerpts are synthetic.

```text
PIKOO_EXTENSIONS {"profile":"pikoo-k1-live-v2","boot_id":17,"session_id":3,"wake_source":"K1","interaction":"chat","uploading":true,"rtc":true,"rtc_permitted":true,"rtc_sharing":true,"rtc_frames":12}
PIKOO_SESSION {"boot":17,"session":3,"ms":94000,"event":"rtc_first_frame","value":5}
```

Use `camera stats` to compare `preview_width`, `preview_height`, `display_frames`, `display_gap_p95_us` (latest 128 intervals) and `display_gap_max_us` for the current or last view. `snapshot_frame` identifies the frozen frame locally. `snapshot_queued` is an attempt, `snapshot_saved` confirms a file, and `photo_links_saved` counts separate activity receipts. Compare `snapshot_failed`, `snapshot_uncertain`, `snapshot_reverified`, `snapshot_error`, `snapshot_write_ms`, `photo_links_waiting` and `photo_links_skipped` after a card problem. Reverification does not replay a write or recreate a link.

The event value is a local view revision. It does not identify a stored photo. A voice-only build reports `pikoo-k1-voice-v2` and omits peer counters.

| Question | Fields to compare | Interpretation |
|---|---|---|
| Is the preview local? | `camera_preview`, `camera_display_frames`, `display_visible` | Check deltas. Rendering does not imply sharing. |
| Is audio leaving? | `microphone_mode`, `uploading`, `uploaded_samples`, `rtc_mic`, `rtc_silence` | Distinguish captured packets from synthesized silence. `rtc_tx`, `rtc_mic` and `rtc_silence` count 40 ms batches containing two 20 ms RTP packets each. |
| Did the microphone fall behind? | `rx_overruns` and `mic_starvations` in `audio stats` | Compare deltas for I²S receive queue overflows and ticks without captured audio after startup. Intentional waits while protecting the opening are excluded. |
| What did the receiver report? | `rtc_audio_reports`, `rtc_audio_loss`, `rtc_audio_peak_loss`, `rtc_audio_peak_behind`, `rtc_audio_peak_jitter_ms` in `network stats` | Audio report count, latest and peak cumulative loss, largest sent-to-reported sequence gap in packets and peak jitter in ms for this WebRTC call. With no reports, delivery is unknown. |
| Did amplifier startup retry? | `amplifier_retries` in `audio stats` | While the output is still silent, the video build may start up to two retries within 40 ms of the first amplifier enable attempt. Only bus timeouts qualify. Compare with `i2s_errors` and `i2c_wait_timeouts`. |
| What did this device send? | `rtc_video_packets`, `rtc_video_markers`, `rtc_video_multi`, `rtc_video_fragmented`, `rtc_video_fu_parts`, `rtc_video_largest`, `rtc_video_over`, `rtc_video_gaps`, `rtc_video_repeated` | RTP packets, frame ends, frames using several packets, frames using FU-A, FU-A parts, largest packet in bytes, packets over 1,300 bytes, sender sequence gaps and repeated or reordered sequences. Multiple packets may just be separate NAL units. |
| What did Live report? | `rtc_video_reports`, `rtc_video_loss`, `rtc_video_peak_loss`, `rtc_video_covered` | Report count, latest and peak cumulative packet loss, frame ends within the reported range. With no reports, receipt is unknown. |
| Why was a local sample skipped? | `rtc_video_expired`, `rtc_video_cancelled` | Samples past the freshness deadline and samples discarded on revocation or a generation change. Both are local, cumulative since boot. |
| Is the opening still buffered? | `rtc_opening_pending_ms`, `rtc_opening_peak_ms` | Current and peak duration of mic audio held for this WebRTC hello. Pending returns to zero on catch-up or hangup. Network and model latency are separate. |
| Did this view reach the sender? | `rtc_permitted`, `rtc_sharing`, `rtc_frames` | Permission, first submitted frame and count are separate. No model acknowledgement is implied. |
| Is the call quiet? | `live_quiet_ms`, `live_idle_blockers` | Bits 1, 2 and 4 mean audible response, work and recent input. |
| Was an opening attempted? | `greeting_requested`, `greeting_audio_received`, `rtc_optional_errors` | Optional opening, observed early audio and rejected optional control sends. These are local observations. |
| Was there a stall? | `rtc_max_gap_ms`, `rtc_drop`, `camera_preview_fps`, `audio_queue_errors`, `playback_gaps` | Compare local playback, rendering and transport separately. |
| Did video slow down or fail? | `rtc_video_slow`, `rtc_video_peak_ms`, `rtc_video_expired`, `rtc_video_errors`, `rtc_video_fault` | Successful submissions over 40 ms, peak successful submission time, expired frames, video pipeline errors and last fault code since boot. Compare counts before and after a call. |
| Is video fresh? | `rtc_frame_peak_ms`, `rtc_frame_late`, `rtc_stale_runs` | Peak submitted age, submitted frames at least 750 ms old and runs of three or more consecutive expirations. Compare counters across the call. |
| Why no hello? | `opening_skipped` in `session trace` | 1 speech, 2 input, 3 active task, 4 unavailable, 5 reply, 6 busy, 7 missed deadline, 8 queue failure. |
| Was shutdown observed? | `rtc_started`, `rtc_closed` | Missing close receipts leave the remote state uncertain. |

Check [hardware evidence](stability.md) before interpreting a counter as a quality measure.

## Read-only performance counters

All boards accept these local commands without connecting to a service or writing to storage. Expect a single `PIKOO_RUNTIME` JSON line. An absent field or `available=0` means the probe is unavailable. Confirm the build and monitor before interpreting empty samples.

| USB | Scope | What to inspect |
|---|---|---|
| `perf status` | All | Session duration, key dispatch and local stop P99 in microseconds, reservation mask and deferrals. On the Audio Board, `key_bus_reads`, `key_bus_errors` and `key_bus_max_us` report reads, failures and the longest read since boot. `touch_deferred` counts polls skipped during microphone transitions. `touch_bus_errors` counts failed touch reads. |
| `heap status` | All | Internal, DMA and external free bytes, largest blocks, allocation failures and historical low water. |
| `tasks status` | All | Sample twice for task runtime deltas. Check stack low water and parked states before diagnosing a stall. |
| `audio stats` | Audio paths | Buffer ms, upload frames, decoding, playback gaps, queue and I²S errors. Compare changes within a call. |
| `network stats` | Available clients | Last observed DNS, TCP, proxy TLS, CONNECT, service TLS, send, first byte and parse times in µs. A reused connection can skip phases. Check `wifi_order_pending` and `wifi_save_failures` after roaming. |
| `storage stats` | All | Pending requests, automatic drafts, maximum read/write times in µs and errors. Wait for commits before export. |
| `camera stats` | Audio Board camera | First frame ms, FPS × 10 and drops. Inspect `frame_wait_us`, `decode_us`, `render_us` and DMA timings separately. |

Sampling includes USB overhead. P99 uses up to 128 recent samples per window. Key timing ends at dispatch or local gating. Verify visible feedback and actual speaker silence separately.

In `network stats`, `live` measures the media tunnel or WebSocket. `ticket` measures the Live session request, `search` covers web search and page extraction, and `backend` covers reasoning and memory summaries. The ticket and search groups appear after use. Each HTTP group reports the latest attempt's `stage`, `elapsed_ms`, `http_status` and phase times. A status of 0 means no complete HTTP response. Compare `attempts`, `retries` and `errors` across snapshots. These are cumulative, so an earlier `last_fault` and `fault_code` can remain visible after success.

Live setup and search may retry one interrupted connection **before the first POST write** if more than 4 s remain. They keep their original deadline. A failed POST, an HTTP error, a cancelled call or a certificate failure cannot trigger this retry. An established call never redials automatically.

On the Audio Board, compare `perf status` before and after opening the viewfinder during a call. `i2c_wait_timeouts` counts requests that exhausted their budget waiting to use the shared bus. `i2c_driver_timeouts` counts timeouts returned by the driver after admission. Both cover all shared devices. Check `key_bus_errors` and `touch_bus_errors` separately. An interrupted gesture needs a fresh press.

- Touch reads reserve both operations together, with a STOP after register selection. A busy bus skips the poll. `touch_bus_busy` counts these skips within `touch_deferred`, which also includes codec contention. A skipped sample cancels the gesture. `touch_reads` counts attempted transactions and `touch_max_us` shows peak duration. Check `touch_last_code`, `touch_last_phase` (1 for selection, 2 for read) and `touch_deadlines` (selection used the entire budget).
- `audio stats` reports `pcm_pool_bytes` when the playback lock is available. This is the space held by reusable PCM pages. Compare it with queued sound in `buffer_ms`. A missing byte count means the player was busy. Sample again.
- In `heap status`, `last_failure_bytes` and `last_failure_caps` identify the last failed allocation size and ESP-IDF capabilities mask. Compare `allocation_failures` and `dma_failures` over the same boot. A failed request may have a successful fallback.
- In `camera stats`, `last_width` identifies the most recent accepted frame (224 or 320). `open_errors`, `native_retries`, `fallback_opens` and `resets` count setup failures, same-preset retries, successful recovery opens and restarts after bad frames or timeouts. Check `last_open_error` and `fallback_reason` even after the live error clears.
- Compare deltas on the same boot. `rejected` groups the frames counted by `drops` by the first check that failed. `frame_timeout` means the driver supplied no frame, `jpeg_invalid` covers invalid input and unexpected source dimensions, and `jpeg_short_input` means the decoder ran out of input. The other counters separate pixel allocation, decoder setup, header parsing, layout, decoding and output size. For visible FPS divide the change in `display_frames` by elapsed seconds during steady preview. The panel can skip older decoded images when newer ones arrive. The last preview setup reports `preview_ring_bytes` as 8192 for internal staging or 0 for direct DMA or no preview yet. `dma_waits` counts preview setups that had to wait for memory. `direct_opens` and `direct_drops` count completed direct-DMA preview opens and their rejected frames.

<a id="live-receipts"></a>

## Read Live timing and usage

On an Audio Board video build, run `network stats` during the call and again after shutdown. The command itself does not contact a service. The following fields are local numbers, not transcripts. Times are in milliseconds except for the sample cost.

| Stage | Fields | Interpretation |
| --- | --- | --- |
| Connection | `rtc_ticket_ms`, `rtc_ready_ms` | Cumulative time from the start of the transport request to the HTTP response and to a usable media and control channel. Includes any Wi-Fi or clock wait inside this request. |
| Handshake | `rtc_handshake_ms` | Time from applying the SDP answer to media and control readiness. In a USB trace, `ice_ms` now measures this and `media_ms` includes the exchange through teardown. |
| Audio arrival | `rtc_first_audio_ms`, `rtc_first_voice_ms` | From the same request to the first valid audio packet and the first above-threshold signal. Audio can precede the control channel. These are receive times. A zero milestone is unobserved. |
| Shutdown | `rtc_close_ack`, `rtc_close_ms` | Receipt of `session.closed` and time waiting after a local close. An acknowledgment can arrive without a valid duration. |
| Cumulative usage | `rtc_usage_valid`, `rtc_usage_ms`, `rtc_usage_final` | When valid, the latest cumulative `usage.seconds` converted to milliseconds. A valid closing value supersedes updates. A missing number stays absent. Never sum snapshots or infer an invoice from these fields. |
| Frame selection | `rtc_video_unchanged`, `rtc_video_refresh` | Deliberate skips and successful refresh submissions on similar scenes. Both are cumulative since boot. A skip is neither packet loss nor confirmation of delivery. |
| Codec work | `rtc_video_sample_us`, `rtc_video_encoded`, `rtc_video_encode_ms` | Last tile comparison in microseconds, encoder calls and accumulated codec time in rounded milliseconds since boot. |

Timing, usage and receiver reports reset on a new media request. Check the same call and boot before computing deltas. If a USB read fails, reopen the port and read `status` first. Check uptime and boot ID before interpreting a discontinuity. Do not automatically resend a paid test.

## Memory and files

**Back up before changing records.** USB deletion targets the supplied ID immediately. USB maintenance has direct local privileges. Voice confirmation rules do not protect an unlocked serial port. A card is readable by whoever holds it.

| Command | Profile and condition | Effect and expected evidence |
|---|---|---|
| `memory status` · `memory check` · `memory check --deep` | All, maintenance | Status reads counts. Both check commands verify SQLite and application records against backup rules. Preserve the image on `storage_failed`. |
| `memory list 0` · `memory tasks 0` · `memory episodes 0` | All, maintenance | Read facts, short activity index or full notes. Offsets 0, 5, 10… Return up to five. |
| `memory search TERM` | All, maintenance | Search facts and activity notes. Check `entries` and `episodes`, including IDs. |
| `memory auto on` · `memory auto off` | All, maintenance | Persist automatic learning preference. Check `auto`. Prior records remain. Future eligible turns may use the LLM when on. |
| `memory forget ID` | All, maintenance | Remove the verified record and any linked pin. Check `saved`, then search again. |
| `agent memory JSON` | All, maintenance | Direct local [memory tool](usage.md). Writes depend on the tool. Inspect `PIKOO_AGENT_MEMORY`. |
| `files status` | Audio Board with SD plugin | Read mount, consent, capacity and recent operation. `mounted` alone cannot prove a save. |
| `files inspect` | Authorized current card, muted standby | Read only. `temporary` counts staging files and `without_signature` counts originals or documents missing a sidecar. |
| `files finish ID` | Same. Back up the card first. This writes to it. | Finish only the matching, signed local staged file. Never overwrite an existing original. Check `ok` and the album. Inspect the card after any interruption. |
| `files enable` · `files off` | Audio Board, maintenance | Persist or revoke file consent. Check `ok`, then `ready`. Existing files remain. |
| `files list 0` · `files list photos 0` | Audio Board, maintenance, authorized card | Read document or photo index by offset. On `unavailable` check [card state](files.md). |

Excerpts in order from `memory status`, `memory check` and `files status`. A successful check cannot guarantee a particular recall.

```text
PIKOO_AGENT_MEMORY {"backend":"sqlite","ok":true,"bytes":86016,"capacity":1572864,"explicit":2,"episodes":1,"auto":true,"busy":false,"requests":0,"summary_errors":0,"save_errors":0}
PIKOO_AGENT_MEMORY {"backend":"sqlite","ok":true}
PIKOO_FILES {"mounted":1,"ready":1,"allowed":1,"bytes":8000000000,"free":7000000000,"error":0,"operation":"none"}
```

## Local controls and tests

**Volume, orientation and plugin overrides can persist across restarts.** Record existing settings first. Check capabilities for your build before issuing a control. These controls need no provider.

| Command | Where to use it | Result to verify |
|---|---|---|
| `extension ID on` · `extension ID off` · `extension ID default` | All, maintenance, compiled and switchable IDs only | Check `PIKOO_EXTENSIONS`. Default removes the override. Hardware and dependencies can still block use. |
| `volume -24` · `volume low` · `volume normal` · `volume higher` · `volume louder` · `volume full` | Voice boards, enabled volume. Numeric request −50…0 dB. | Start low. Inspect actual `gain_db`, `at_limit` and `saved`. |
| `tx hold` | Voice boards during upload, fault tests only | Existing call may incur charges. Pause the sender for 1500 ms. Audio can drop. Check `tx_holds`. |
| `tone` | Idle voice board, enabled audio, over 5 s between tests | Audible local test. Check speaker readiness on silence. |
| `rotate 90` · `rotate 270` · `rotate 0` · `rotate 180` | Both displays support 90/270, only Audio Board supports 0/180 | Verify orientation and touch mapping after restart. |
| `button check` · `button check off` | Idle Audio Board | Temporary key test. Expect `PIKOO_BUTTON check=armed duration_ms=15000`. |
| `display sample` · `display review` · `touch check` | Audio Board with relevant modules ready | Inspect display and `PIKOO_TOUCH` events locally. No photo consent is issued. |
| `touch trace` · `touch stop` | Audio Board touch | Report raw and mapped coordinates and rotation for 30 seconds. Stop early if needed. |
| `touch calibrate` | Muted Audio Board in standby with camera and call closed | Tap five targets within a minute. Read `flip_mask` as 0 matching, 1 horizontal, 2 vertical, 3 both, -1 inconclusive. Local only, no capture or settings change. |
| `rgb status` · `rgb test colors` · `rgb test off` | Audio Board, use effects only when idle | Inspect `PIKOO_RGB` and the ring. [More patterns](audio-board.md). |
| `eyes freeze` · `eyes resume` | DualEye | Pause and resume the display animation. |

Use [body.py](usage.md) with the [tool reference](family-tools.md). A serial command cannot confirm file deletion, reading or lens sharing.

## Host tools for all three boards

**Verify the target board, export and private backup first.** Installation or restore can overwrite data. Wi-Fi settings can reconnect after reboot. Close serial monitors. Examples are argument patterns, with uppercase placeholders. Firmware preflight is local. The transfer utility enters muted maintenance automatically and has no dry run.

[device.py](../tools/device.py) · `python tools/device.py ACTION --port PORT`

| ACTION and arguments | Effect and evidence |
|---|---|
| `backup --backup NEW_DIR` | Read and verify the whole Flash. Protect the image and manifest together. |
| `install --board BOARD --build DIR --backup VERIFIED_DIR` | First installation writes boot, table and application. Match the verified device. Follow [setup](getting-started.md) for `--config` requirements. |
| `upgrade --board BOARD --build DIR` | Same layout only. Verify running version and storage after reboot. |
| `migrate-layout --board BOARD --build DIR --backup NEW_DIR --dry-run` | Local build checks only. [Migration gates](storage.md) apply before any writes. |
| `configure --agent-file MARKDOWN` | Update only nonempty Agent fields and reboot a configured board. Use `--dry-run` first. Requires firmware supporting [standalone import](configuration.md). |
| `configure --search-file JSON` | Replaces the search provider and key, then reboots. Keep a private backup and check with `--dry-run` first. See [search routing](configuration.md#separate-deepseek-search). |
| `configure --config JSON --agent-file MARKDOWN` | Replace service settings and reboot. The Markdown argument is optional. Check provider readiness without printing credentials. |
| `restore --backup VERIFIED_DIR` | Overwrite all 16 MiB on the same device. Later data can be lost and deleted content can return. Require verification against the image. |
| `diagnose --command LINE` | Effects depend on the supplied command. Use `status` first. |

[local-agent-usb.py](../tools/local-agent-usb.py) · `python tools/local-agent-usb.py --port PORT OPERATION`

| OPERATION and arguments | Effect and evidence |
|---|---|
| `export NEW_FILE` · `export NEW_FILE --v3` · `export NEW_FILE --legacy` | Export a verified native backup or a v3 or v2 copy. Neither older format can represent new photo links. Use a new path. Failure to convert requires keeping the native copy. |
| `restore FILE` | Verify native backup checksum, replace the working database and reboot. Check counts and `memory check`. |
| `import FILE` · `recover FILE` | Legacy v2 replacement on a working store, followed by reboot. Neither repairs an unmountable database. Preserve the device image on rejection. |
| `provision --config JSON` · `forget` | Replace or remove service configuration. Preserve family records. Verify acceptance and reboot to apply. |
| `reboot` | Discard volatile context. Recheck the port after restart. |

[Configuration](configuration.md) · [Backup formats](storage.md) · [Troubleshooting](troubleshooting.md)

## Reading power diagnostics

Both read-only commands return `PIKOO_POWER`. Check `pm` and `meter` before using the counters. `locks` counts Pikoo performance leases, each holding maximum frequency and preventing automatic sleep. `blockers` adds the active flags below. A USB data host (`usb_host=1`) and driver locks can prevent automatic sleep even at zero. `cpu_mhz` is a live sample taken during USB activity. Use an external meter to measure current.

| Bits | Meaning |
|---|---|
| 1, 2, 4, 8 | Live, camera, reserved legacy vision, library |
| 16, 32, 64, 128 | Network, audio, local wake, display |
| 256, 512, 1024 | SD operation, SQLite operation, backend |
| 2048, 4096, 8192 | USB maintenance, startup, sensor |

`button check` suppresses actions for 15 seconds. Test short and long events on each key and release all keys before it ends. A diagnostic event does not authorize a call, a save or a deletion.

On Audio Board, `status` reports the network count in `wifi_saved`, [phone setup](configuration.md#wifi-setup) in `wifi_setup` and radio activity in `wifi_radio`. During `button check`, `K1K2.hold` tests the gesture without opening a hotspot. During setup only USB status queries are accepted.

### Verify the Audio Board backlight

Close the viewfinder and library and let any hint expire. In standby read `status`. `screen_sleep=true` means the driver sent the panel sleep commands without reporting a transfer error. `display_visible=false` means the software has no lit frame. Also check `backlight_held_low=true`, `backlight_signal_high=false` and `backlight_errors=0`. These report a low pad hold, no high pulse during the sample and the number of backlight operation errors since boot.

From standby run `display sample` or `display review`. A local test image appears for about 15 seconds, then turns off without starting the camera, vision or voice. Expect high pulses during the test and check the three fields again afterward. USB samples the pin only on request. Check for glow in the dark on battery power. Pin readings cannot measure total current.

## Round-board capture diagnostics

`status` exposes `profile` and `keys`. On the standard round build, inspect `camera stats` and `session trace` around a physical K2 tap. `snapshot_queued` counts accepted writes. `snapshot_saved` requires a verified receipt. `snapshot_failed` and `snapshot_uncertain` are separate outcomes. Check the album after an uncertain result before trying a new shot. `photo_links_waiting`, `photo_links_saved` and `photo_links_skipped` describe independent activity links. A saved photo may have no link. `display_gap_p95_us` and `display_gap_max_us` measure spacing of completed previews in microseconds.

`snapshot_pending` counts outstanding saves, including the active write and receipts waiting for processing. `snapshot_peak` is the high-water mark since boot. The initial limit of four can grow to 12 when PSRAM allows. An older receipt still counts but cannot overwrite a newer on-screen result.

Read `network stats` after the last frame and before another connection attempt. The feedback counters reset for each online attempt. `rtc_video_through` is the span from the first local video sequence through the highest sequence in a matching receiver report. `rtc_video_covered` counts frame ends within that span. Missing packets can lie inside it. `rtc_video_fraction` is the largest reported loss fraction in units of 1/256. `rtc_video_nack` and `rtc_video_pli` count feedback messages, not missing frames. A picture request alone does not prove packet loss.

Local `video check` exercises small and fragmented pictures. Expect equal `wire_out` and `wire_in`, equal `bytes_out` and `bytes_in`, nonzero `fu_parts` and all six complete frame callbacks. `packet_loss` or `video_receive` here identifies the on-board loopback path. For `video link`, compare `v_packets`, `v_markers`, `v_reports`, `v_through`, `v_covered` and `v_peak_loss` independently of the model reply.

Use a muted, idle video build with Wi-Fi off and the library closed. `video check` uses synthetic local media. **Online tests may incur charges.** `video route` probes the configured route. `video link` sends synthetic bars and generated audio to Live. Each of `video card 224` and `video card 320` runs one online blind check with a random shape and silent audio. The input is 224 × 168 or 320 × 240 and the regular encoder reduces it to 128 × 96. For a card, `synthetic_ok` requires sufficient frames sent, an audible reply with the expected color and shape, and acknowledgements for the prompt and close. `video_unconfirmed` means the pattern could not be verified. `partial` means the transport checks were incomplete. No camera, microphone or speaker is used. Neither a diagnostic nor a model can press the shutter. Restore the previous mute setting after testing. See [comparison protocol](stability.md#call-and-snapshot-comparison).
