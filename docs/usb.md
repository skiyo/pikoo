# USB command reference

**English** · [简体中文](usb.zh-CN.md) · [Documentation](README.md) · [Firmware](firmware.md) · [Data flow](../SECURITY.md)

> **Experimental build privacy notice** — On the Audio Board built with `--live-video`, holding K1 dials and starts the camera. Live receives video once connected. Charges may apply. Hold K3 in standby for the album. See [video controls and test limits](camera.md#live-12-transport-experiment). The regular controls below apply to the default build.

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
| `wake` · `stop` · `end` | Voice boards | Request a Live call, interrupt current output, or end and clear context. Check `state` and `upload`. |
| `wake test on` · `wake test off` | Wake enabled, maintenance, network idle | Arm before unmuting. Require `wake_test=1`. Exit before five-minute expiry following [test steps](stability.md). |
| `wake trace` · `wake capture` | Unmuted idle, wake enabled | Sensitive detector diagnostics. Use the [wake test tooling](../models/hi-pikoo/README.md) privately. |
| `agent ask TEXT` | All, maintenance with Wi-Fi build and LLM | Online request, may invoke authorized tools and writes. Wait for `PIKOO_AGENT_REPLY`. USB text cannot auto-save a work. |

```text
diag: board=waveshare-audio-v1.1 ... state=5 ... muted=1 upload=0
PIKOO_SESSION {"boot":17,"session":3,"ms":82130,"event":"K1_hold","value":1000}
```

## Camera and voice diagnostics

The display reports dimming as `screen_dim`. `photo_storage` and `photo_memory` report the card and SQLite receipts separately. Values are 0 for no action, 1 for pending, 2 for committed, and 3 for failed. A dimmed review requires a new confirmation after the panel has been bright for 600 ms.

On an Audio Board with the camera compiled in, compare two `status` snapshots from the same `boot_id`. Inspect `session trace` before its 64 events roll over. The following **illustrative excerpts** omit other fields. The first is a review during chat. The second shows what can happen after a separate local confirmation. A tap on the review checkmark records `touch_confirm` before `vision_confirm`. K3 records `K3_short` instead.

```text
PIKOO_EXTENSIONS {"boot_id":17,"session_id":3,"photo_stage":"review","confirmation_ready":true,"interaction":"chat","live_open":true,"uploading":true,"vision_stage":"idle"}
PIKOO_SESSION {"boot":17,"session":3,"ms":94000,"event":"vision_confirm","value":12}
PIKOO_SESSION {"boot":17,"session":3,"ms":94010,"event":"vision_queued","value":12}
PIKOO_SESSION {"boot":17,"session":3,"ms":94022,"event":"vision_queue_ms","value":12}
PIKOO_SESSION {"boot":17,"session":3,"ms":95110,"event":"vision_uploaded","value":0}
PIKOO_SESSION {"boot":17,"session":3,"ms":97300,"event":"vision_result_ms","value":3300}
PIKOO_SESSION {"boot":17,"session":3,"ms":98200,"event":"vision_offered","value":12}
PIKOO_SESSION {"boot":17,"session":3,"ms":98300,"event":"vision_accepted","value":12}
PIKOO_SESSION {"boot":17,"session":3,"ms":99500,"event":"vision_audio_ms","value":5500}
PIKOO_SESSION {"boot":17,"session":3,"ms":102700,"event":"vision_drained","value":3200}
```

`vision_drained` measures milliseconds from first confirmed voice to playback drain. After standalone analysis, look for `chat` next. A receipt alone cannot prove playback. On an explicit restart at the same answer, `vision_context_sent` and `vision_context_failed` report whether text entered the send queue. They do not confirm remote delivery.

| Question | Fields to compare | Interpretation |
|---|---|---|
| What is on screen? | `photo_stage`, `camera_preview`, `confirmation_ready` | `idle`, `preview`, `capturing`, `review`, `sending` or `answer`. Preview needs a fresh frame. The 600 ms guard alone grants no consent. |
| Is real audio leaving? | `interaction`, `microphone_mode`, `uploading`, `uploaded_samples`, `photo_silence_frames` | Check sample deltas. An open Live session in `preparing` can be sending synthetic silence only. |
| Did shooting start a call? | `session_id`, `live_attempts`, `vision_reuse`, `vision_preconnects` | Reuse counts confirmations during connected chat. Preconnects count photo-initiated attempts. `photo_resume` labels this entry, even from standby. |
| Is a request moving? | `vision_worker`, `vision_stage`, `camera_confirmed_requests`, `camera_http_status` | The worker flag reports creation. The counter records eligible confirmations before upload. Status 0 means no HTTP status was recorded. |
| When was it heard? | `vision_result_ms`, `vision_audio_ms` | Both start at confirmation. The first ends at worker completion. The second ends when a voiced speaker write is observed. Zero can mean pending. An acknowledgment alone proves no playback. |
| Why was it slow? | `active_transports`, `http_deferred`, `internal_min`, `internal_largest`, `psram_peak`, `vision_stack_free` | Active Live socket plus HTTP exchanges, excluding idle HTTP clients. Deferrals indicate pressure. Heap and stack figures are bytes. |
| Why is the call still open? | `live_quiet_ms`, `live_idle_blockers` | The first field counts quiet milliseconds. The second is a bit mask for speech (1), work (2), settling input (4, at most 3 more seconds) and photo delivery (8). The `idle_farewell` event records elapsed quiet time at sign-off. |
| Did audio or video stall? | `camera_first_frame_ms`, `camera_preview_fps`, `camera_display_frames`, `playback_gaps`, `playback_gap_max_us`, `audio_queue_errors` | Compare frame deltas and gap counters. The maximum gap is in microseconds. |
| Was an old result rejected? | `vision_cancelled`, `vision_stale` | A cancellation can finish before a reply exists. These counters need not match. |

`vision_stage` follows `waiting_network` → `queued` → `encoding` → `uploading` → `waiting_result`. Terminal values are `completed`, `failed` and `cancelled`. `idle` means no active workflow. Encoding streams during upload, so the intermediate states are not independent timers. A poll can miss a short transition.

In a standalone flow, confirmation can precede the new Live session ID. Match request numbers on `vision_confirm`, `vision_queued`, `vision_offered` and `vision_accepted` within the same boot. `vision_queue_ms` measures the wait for HTTP admission. `vision_uploading` marks the start of the write. During upload, `status` reports the fraction of the request body written locally in `vision_upload_percent`. `vision_uploaded` marks the end of the local request write. The server may still reject it. The other `_ms` events report time since confirmation. [Resolve missing results](troubleshooting.md#photo-or-voice) · [Sampled acceptance](stability.md#camera-and-voice-on-the-same-board)

## Read-only performance counters

All boards accept these local commands without connecting to a service or writing to storage. Expect a single `PIKOO_RUNTIME` JSON line. An absent field or `available=0` means the probe is unavailable. Confirm the build and monitor before interpreting empty samples.

| USB | Scope | What to inspect |
|---|---|---|
| `perf status` | All | Session duration, key dispatch and local stop P99 in microseconds, reservation mask and deferrals. On the Audio Board, `key_bus_reads`, `key_bus_errors` and `key_bus_max_us` report reads, failures and the longest read since boot. `touch_deferred` counts polls skipped during microphone transitions. `touch_bus_errors` counts failed touch reads. |
| `heap status` | All | Internal, DMA and external free bytes, largest blocks, allocation failures and historical low water. |
| `tasks status` | All | Sample twice for task runtime deltas. Check stack low water and parked states before diagnosing a stall. |
| `audio stats` | Audio paths | Buffer ms, upload frames, decoding, input gaps, local playback gaps, queue and I²S errors. `narration_refills` counts new playbacks that rebuffer after a drained greeting or photo narration. `narration_refill_us` reports the last such interval separately from gaps within playback. A software gap alone cannot establish a hardware DMA underrun. |
| `network stats` | Available clients | Last observed DNS, TCP, proxy TLS, CONNECT, service TLS, send, first byte and parse times in µs. A reused connection can skip phases. Check `wifi_order_pending` and `wifi_save_failures` after roaming. |
| `storage stats` | All | Request and photo backlog, draft flag, read/write maxima in µs and errors. Wait for pending work before export. |
| `camera stats` | Audio Board camera | First frame ms, FPS × 10, drops, recognition and playback ms. Timings in µs include frame wait (`frame_wait_us`), conversion or decode (`decode_us`), rendering (`render_us`), total draw including rendering (`transfer_us`) and age of the displayed frame from camera DMA timestamp to draw completion (`sensor_to_lcd_us`). Compare `preview_frames` and `display_frames` over the same interval. |

Sampling includes USB overhead. P99 uses up to 128 recent samples per window. Key timing ends at dispatch or local gating. Verify visible feedback and actual speaker silence separately.

On the Audio Board, compare `perf status` before and after opening the viewfinder during a call. `i2c_wait_timeouts` counts requests that exhausted their budget waiting to use the shared bus. `i2c_driver_timeouts` counts timeouts returned by the driver after admission. Both cover all shared devices. Check `key_bus_errors` and `touch_bus_errors` separately. An interrupted gesture needs a fresh press.

- Touch reads reserve both operations together, with a STOP after register selection. A busy bus skips the poll. `touch_bus_busy` counts these skips within `touch_deferred`, which also includes codec contention. A skipped sample cancels the gesture. `touch_reads` counts attempted transactions and `touch_max_us` shows peak duration. Check `touch_last_code`, `touch_last_phase` (1 for selection, 2 for read) and `touch_deadlines` (selection used the entire budget).
- In `heap status`, `last_failure_bytes` and `last_failure_caps` identify the last failed allocation size and ESP-IDF capabilities mask. Compare `allocation_failures` and `dma_failures` over the same boot. A failed request may have a successful fallback.
- In `camera stats`, `last_width` identifies the most recent accepted frame (224 or 320). `open_errors`, `native_retries`, `fallback_opens` and `resets` count setup failures, same-preset retries, successful recovery opens and restarts after bad frames or timeouts. Check `last_open_error` and `fallback_reason` even after the live error clears.
- Compare deltas on the same boot. `rejected` groups the frames counted by `drops` by the first check that failed. `frame_timeout` means the driver supplied no frame, `jpeg_invalid` covers invalid input and unexpected source dimensions, and `jpeg_short_input` means the decoder ran out of input. The other counters separate pixel allocation, decoder setup, header parsing, layout, decoding and output size. For visible FPS divide the change in `display_frames` by elapsed seconds during steady preview. The panel can skip older decoded images when newer ones arrive. The last preview setup reports `preview_ring_bytes` as 8192 for internal staging or 0 for direct DMA or no preview yet. `dma_waits` counts preview setups that had to wait for memory. `direct_opens` and `direct_drops` count completed direct-DMA preview opens and their rejected frames.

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

For structured actions use [body.py](usage.md) with the [tool reference](family-tools.md). A local command cannot authorize photo upload, reading or deletion of a library file.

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
| `configure --config JSON --agent-file MARKDOWN` | Replace service settings and reboot. The Markdown argument is optional. Check provider readiness without printing credentials. |
| `restore --backup VERIFIED_DIR` | Overwrite all 16 MiB on the same device. Later data can be lost and deleted content can return. Require verification against the image. |
| `diagnose --command LINE` | Effects depend on the supplied command. Use `status` first. |

[local-agent-usb.py](../tools/local-agent-usb.py) · `python tools/local-agent-usb.py --port PORT OPERATION`

| OPERATION and arguments | Effect and evidence |
|---|---|
| `export NEW_FILE` · `export NEW_FILE --legacy` | Write a private verified native file or a compatible v2 export. Use a new path. Failure to convert requires keeping the native copy. |
| `restore FILE` | Verify native backup checksum, replace the working database and reboot. Check counts and `memory check`. |
| `import FILE` · `recover FILE` | Legacy v2 replacement on a working store, followed by reboot. Neither repairs an unmountable database. Preserve the device image on rejection. |
| `provision --config JSON` · `forget` | Replace or remove service configuration. Preserve family records. Verify acceptance and reboot to apply. |
| `reboot` | Discard volatile context. Recheck the port after restart. |

[Configuration](configuration.md) · [Backup formats](storage.md) · [Troubleshooting](troubleshooting.md)

## Reading power diagnostics

Both read-only commands return `PIKOO_POWER`. Check `pm` and `meter` before using the counters. `locks` counts Pikoo performance leases, each holding maximum frequency and preventing automatic sleep. `blockers` adds the active flags below. A USB data host (`usb_host=1`) and driver locks can prevent automatic sleep even at zero. `cpu_mhz` is a live sample taken during USB activity. Use an external meter to measure current.

| Bits | Meaning |
|---|---|
| 1, 2, 4, 8 | Live, camera, vision, library |
| 16, 32, 64, 128 | Network, audio, local wake, display |
| 256, 512, 1024 | SD operation, SQLite operation, backend |
| 2048, 4096, 8192 | USB maintenance, startup, sensor |

Use `button check` for 15 seconds of action suppression. A 1 indicates a pressed key. Look for K1.hold, K2.hold or K3.short and release all keys afterward. Check `session trace` for debounced edges such as `K1_down` and `K1_up`. The release `value` is the duration in milliseconds. Tapping K1 or K2 only records these edges. Compare `status` fields `audio_powered`, `key_guard`, `wake_listening`, `sd_retries` and `sd_generation` with [acceptance checks](stability.md).

On Audio Board, `status` reports the network count in `wifi_saved`, [phone setup](configuration.md#wifi-setup) in `wifi_setup` and radio activity in `wifi_radio`. During `button check`, `K1K2.hold` tests the gesture without opening a hotspot. During setup only USB status queries are accepted.

### Verify the Audio Board backlight

Close the viewfinder and library and let any hint expire. In standby read `status`. `screen_sleep=true` means the driver sent the panel sleep commands without reporting a transfer error. `display_visible=false` means the software has no lit frame. Also check `backlight_held_low=true`, `backlight_signal_high=false` and `backlight_errors=0`. These report a low pad hold, no high pulse during the sample and the number of backlight operation errors since boot.

From standby run `display sample` or `display review`. A local test image appears for about 15 seconds, then turns off without starting the camera, vision or voice. Expect high pulses during the test and check the three fields again afterward. USB samples the pin only on request. Check for glow in the dark on battery power. Pin readings cannot measure total current.
