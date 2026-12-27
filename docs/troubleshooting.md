# Troubleshooting

**English** | [简体中文](troubleshooting.zh-CN.md) · [Documentation](README.md)

## Start with what happened

| Symptom | First comparison |
|---|---|
| No greeting | On Audio Board hold K1 and speak after the cue. Check for `opening_armed` and `opening_skipped` in the trace. Quiet for about 1.5 seconds lets the device request one hello. DualEye can use BOOT. |
| Pikoo talks but cannot wink | Check for DualEye, a ready display and `eyes` in [capabilities](capabilities.md). Audio Board has a status panel. |
| I see an image but get no response | Compare [speech, local preview and sent frames](#photo-or-voice). |
| A tool is missing from the model request | Compare the [manifest and Skill](../firmware/plugins/README.md), board settings and latest request. Rebuild after changing a Skill. |

Start with USB `status`. Check board and build, plugin readiness, network and time, service authentication, then tool receipts. Change one layer at a time.

### When the device drops a call or loses a result

| Symptom | Next step |
|---|---|
| Ringback in a quiet room | Capture `status` and `session trace` before another call. Compare boot ID and wake source in the [diagnostic guide](stability.md). A wake score alone cannot establish the cause. |
| Cue, then silence | Check `microphone_mode`, `uploaded_samples` and the first failure. A missing optional greeting alone is inconclusive. |
| A saved detail seems missing | In [USB maintenance](usb.md), check `memory status`, then `memory search TERM` with a distinctive word. Compare ID and write receipt. A missed recall can coexist with a committed row. |
| Failed SQLite check or interrupted migration | Stop changes. Preserve the full image and verified pre-migration export. Check [storage recovery](storage.md) before retrying. Avoid replaying an older slot. |
| Missing file or interrupted reading | Use `files status`. Check consent, free space and the original card. Copy a rejected file privately on a computer. Never bypass verification. For reading, check Live and confirm again in the [library](files.md). |

## Photo or voice?

Compare two [read-only USB snapshots](usb.md#camera-and-voice-diagnostics) in the same call.

| Symptom | Check | Next action |
| --- | --- | --- |
| K2 does nothing | Is the call in video chat? Is the file service ready? | Tap and release before one second. Compare `camera stats` and `files status`. A hold, a dropped sample or an unsupported card must never schedule a later shot. |
| Local preview only | `rtc`, `rtc_permitted`, `rtc_sharing`, `rtc_frames` | Wait for the connected cue, a fresh displayed frame and a new submission. |
| The model describes the old scene | Are fresh frames being submitted? | Hold the subject still. Check `rtc_frames` and ask a neutral question. Saving locally does not select a frame for Live. |
| Audio continues after video pauses | `rtc_pressure`, `rtc_voice_only` or `rtc_retry` in the trace | One retry is allowed after five healthy seconds for a previously shared view. Check load and screen visibility. |
| The lens closed with `rtc_pressure` | Correlate the event time with `rtc_video_errors` and `rtc_video_fault` for the same call | −2 means no fresh preview, −3 sustained CPU starvation, −4 encoder unavailable, −5 encode failure, −6 three consecutive expired frames on older builds (now `rtc_stale` keeps local preview and retries fresh frames), −7 transport rejection. A nonnegative value records free internal bytes under resource pressure. Check audio queues too. |
| Both stop | `last_disconnect_reason`, `live_quiet_ms` and audio errors | Separate a manual hangup, idle goodbye and failure. There is no automatic redial. |
| An old photo has no star | Verify the card, signature and SQLite | The local [album](files.md) never submits another image. A video call creates no photo receipt. |

### The screen goes dark during a lookup

Before power cycling, compare `boot_id` and uptime in `status`. Capture `session trace`, `network stats` and `heap status`. If the boot ID is unchanged and uptime kept increasing, check for a call ending followed by `standby_idle`. A dark panel alone cannot identify an out-of-memory reset.

Read one session at a time. `search_submit` gives the allowed milliseconds, `search_http` the HTTP outcome and `search_cancel` a cancelled lookup. A zero outcome can also mean the request never acquired resources. Compare the search attempt counter. A later `ticket_http` belongs to setup of that call. For a dropped call, check `rtc_fault_code` and the closing event. `rtc_peer_eof` means the media stream closed, `rtc_write_timeout` means the write stalled, and `rtc_channel_down` means the data channel disconnected. These observations alone cannot locate the fault beyond the device. The trace saves report counts and peak loss when the sender detects a failure during chat. Zero reports give no evidence of delivery.

<a id="picture-age"></a>

### The viewfinder moves but the answer describes an old picture

Use a simple object with a different shape and color. Compare two [network snapshots](usb.md#live-receipts) within the same call.

| What changes | Next check |
| --- | --- |
| Only `rtc_video_unchanged` grows | A similar view was skipped. Hold the new subject steady and look for a refresh or a new marker. |
| Expiry, cancellation or a voice-only state | Check the screen, microphone queue and permission. A fast LCD alone cannot establish sharing. |
| Markers grow but coverage stops or loss rises | Check the media proxy, network and receiver feedback. Never count skipped views as lost packets. |
| Coverage grows, answer stays wrong | Test with a new non-sensitive object. Coverage proves neither decoding nor recognition. |
| USB read interrupted | Reopen the port. Compare boot ID, uptime and close receipt before deciding whether the device restarted. Do not repeat a paid call automatically. |

## Collect a safe status snapshot

```sh
python -m serial.tools.list_ports
python tools/device.py diagnose --port PORT --command status
```

Record the board, firmware version, status and `PIKOO_EXTENSIONS`. Redact private information before sharing the output. Close competing serial monitors.

1. **Profile, drivers and readiness.** Identify the board and image commit, then read driver instances and models in `drivers`, `interaction_preset` and `display_view`. For `absent`, check build selection. For `disabled`, inspect USB overrides, `device.json` and dependency switches. For `unavailable`, check wiring, initialization and card presence. Visually verify an SPI panel that reports `ready`.
2. **Network and time.** Wi-Fi `needs_config` calls for network settings. For `connecting`, check SSID, signal and address assignment. After connection, check device time and certificates. Test offline USB memory separately where needed.
3. **Services and tools.** Check the erroring Live, LLM or Search endpoint, model, credentials and permissions. The `*_configured` flags report configuration. Read tool receipts for actual hardware behavior, including application and persistence.

| Symptom | What to check | Next step |
|---|---|---|
| No `agent state` or `agent capabilities` receipt | Confirm muted standby and USB ownership | Read `PIKOO_DEVICE` in the active monitor or use the [USB console](firmware.md). |
| `permission_denied` | Latest wording, requested action and confirmation | Restate your own intent. Quoted material cannot grant permission. [Policy](capabilities.md) |
| `unknown_tool` or `capability_unavailable` | Build, plugin switches and live state | Compare capability and state. A tool may disappear between selection and execution. |
| `persistence_failed` | `applied`, `saved` and actual setting | Read state before another relative change. Recheck after reboot. |
| `memory_full` / `storage_full` | Check page and journal space | [Back up](firmware.md), find the target by ID and remove only confirmed records. |
| `city_required` / `clock_unsynced` / `weather_unverified` | City, clock, dated sources | Specify a city, sync time and check the sources. Allow up to 60 seconds for a forecast. |
| `not_probed` | Hardware is still unverified | [Check preview and permissions](camera.md) during an authorized call. |
| No USB port | Data cable, direct connection, power, OS device permissions | Re-list ports; try a known data cable; inspect board power |
| Port exists but busy/times out | Another monitor or application holds the port | Close it; use one maintenance process; re-list after reset |
| `MIC OFF` | Mute state, especially following USB export/configuration | Send `unmute`; do not rebuild |
| `USB SETUP` | Missing/invalid configuration | Validate the private JSON, run `configure`, inspect status |
| Wi-Fi cannot connect | 2.4 GHz SSID/password, signal and access restrictions | Correct configuration; try a normal reachable network |
| TLS fails | Endpoint hostname, certificate chain, device time and network | Repair certificate/connectivity; verification cannot be disabled |
| HTTP 401/403 | Which service failed, key validity, model permission | Replace only that service's settings, then retry |
| HTTP 429 | Provider rate/quota limits | Check provider usage; allow backoff; avoid rapid manual retries |
| Voice works, tools fail | Independent LLM URL/model/key and function support | Inspect backend error; test a read-only list request |
| `search_unavailable` | Search configuration, provider availability, network | Check `search.enabled`, independent credentials and protocol before retrying |
| Cannot read a webpage | Tavily extraction enabled, same origin, HTTPS target | Check `extract_url`; unsupported adapters cannot read arbitrary URLs |
| Broken speech | Wi-Fi jitter, streaming errors, playback queues, heap | Lower concurrent load; collect counters; test at low volume |
| Silent speaker | Mute, volume, connector and supply | Verify wiring/power, unmute; acoustic check only when appropriate |
| Black screen still glows in standby | Close the camera and library. Check `screen_sleep`, `backlight_held_low` and `backlight_signal_high` | Run the [backlight check](usb.md#verify-the-audio-board-backlight). Also check on battery power to distinguish panel glow from the ring or charging LED. |
| Dark display during chat | `screen_sleep` and `brightness_percent` | Ask to turn on the screen first, then adjust brightness. |
| Body command not applied | Actual tool receipt, Live routing and reasoning errors | Query actual state before retry; use a stable USB call ID for relative retries |
| Wrong display orientation | Saved mounting direction | Use `rotate 90` or `rotate 270` on DualEye. Audio Board also accepts `rotate 0` and `rotate 180` |
| Lens unavailable | Inspect `camera_error`, display readiness and brightness | Power off before checking connectors. |
| Preview fails after a call | Look for `cam_dma_config` and a 16384-byte allocation failure in USB logs | Build with `CONFIG_CAMERA_PSRAM_DMA=y`. Existing build directories can retain old settings. Set `PIKOO_BUILD_DIR` to a fresh directory and use the same path for the installer. |
| USB powers the board but no icon appears | `display_usb_host`, cable data support and panel brightness | Test a data cable directly. The onboard light indicates charging |
| Card does not mount | `sd`, `sd_error` and `sd_busy` | Enable `sd` and check again after the mount attempt |
| Installation says backup mismatch | Backup does not match present device contents | Stop; retain old backup and create a new verified backup if intentional |
| Upgrade says partition mismatch | Image/layout not appropriate for this device | Check the documented migrate-layout flow |

## USB transfer rejected

The transfer utility requires muted standby with upload disabled. It requests that state automatically before sending a snapshot or configuration. If the device rejects or times out, inspect status, ensure no active monitor is competing, and confirm compatible firmware. Import must be a valid snapshot under 48 KiB after normalization. Export requires a new output filename. Import and forget need reboot before use.

## Wake and audio diagnosis

Check the board ID and `PIKOO_EXTENSIONS` in `status`. A round-board K1 call can share speech and images and incur charges. For a local detector test, explicitly enable the wake plugin and use `wake test`. End the test before checking a call. DualEye retains BOOT and enabled voice wake.

For intermittent gaps, record whether queue underruns, frame-send errors, reconnects or heap pressure occur. A desktop latency number is not the provider latency on your Wi-Fi. Do not claim a fix based only on an eye animation or a successful HTTP request.

## Recovery and escalation

If a reset changes the USB device name, select the new port. Full-Flash restore overwrites configuration and data and belongs to recovery, not routine updating; see [firmware](firmware.md). If problems persist, submit exact reproduction steps and redacted diagnostics with the board and build identity. [FAQ](faq.md) explains expected behavior; [security](../SECURITY.md) covers private reporting.

[Shared activities and local files](storage.md)
