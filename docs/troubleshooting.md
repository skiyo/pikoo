# Troubleshooting

**English** | [简体中文](troubleshooting.zh-CN.md) · [Documentation](README.md)

## Start with what happened

| Symptom | First comparison |
|---|---|
| A child tries “Hi, Pikoo” and gets no greeting | Try BOOT on DualEye or K2 on Audio Board. If that works, check mute and the [wake detector](../models/hi-pikoo/README.md). A missed wake and a failed service connection need different checks. |
| Pikoo talks but cannot wink | Check for DualEye, a ready display and `eyes` in [capabilities](capabilities.md). Audio Board has a status panel. |
| A photo is visible but there is no answer | [Review](camera.md) waits for a new physical confirmation. Discard the photo if you did not intend to send it. |
| A tool is missing from the model request | Compare the [manifest and Skill](../firmware/plugins/README.md), board settings and latest request. Rebuild after changing a Skill. |

Start with USB `status`. Check board and build, plugin readiness, network and time, service authentication, then tool receipts. Change one layer at a time.

### When the device drops a call or loses a result

| Symptom | Next step |
|---|---|
| Ringback in a quiet room | Capture `status` and `session trace` before another call. Compare boot ID and wake source in the [diagnostic guide](stability.md). A wake score alone cannot establish the cause. |
| Cue, then silence | Read the first failure and both greeting flags. Compare `audio_tx_errors` with `audio_rx_errors`. Repeat on a stable network. Power off before changing modules. A missing camera should leave voice available. |
| A saved detail seems missing | In [USB maintenance](usb.md), check `memory status`, then `memory search TERM` with a distinctive word. Compare ID and write receipt. A missed recall can coexist with a committed row. |
| Failed SQLite check or interrupted migration | Stop changes. Preserve the full image and verified pre-migration export. Check [storage recovery](storage.md) before retrying. Avoid replaying an older slot. |
| Missing file or interrupted reading | Use `files status`. Check consent, free space and the original card. Copy a rejected file privately on a computer. Never bypass verification. For reading, check Live and confirm again in the [library](files.md). |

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
| `not_probed` or review cannot send | First frame, displayed photo, `confirmation_ready` | [Wait for review](camera.md) and confirm again after any failed request. |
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
| Dark display during chat | `screen_sleep` and `brightness_percent` | Ask to turn on the screen first, then adjust brightness. |
| Body command not applied | Actual tool receipt, Live routing and reasoning errors | Query actual state before retry; use a stable USB call ID for relative retries |
| Wrong display orientation | Saved mounting direction | Use `rotate 90` or `rotate 270` on DualEye. Audio Board also accepts `rotate 0` and `rotate 180` |
| K1 shows `CAMERA NOT READY` | Inspect `camera`, `camera_error`, display readiness and brightness | Power off before checking the J3 ribbon and module. Use `button check` to verify the physical input |
| Preview fails after a call | Look for `cam_dma_config` and a 16384-byte allocation failure in USB logs | Build with `CONFIG_CAMERA_PSRAM_DMA=y`. Existing build directories can retain old settings. Set `PIKOO_BUILD_DIR` to a fresh directory and use the same path for the installer. |
| USB powers the board but no icon appears | `display_usb_host`, cable data support and panel brightness | Test a data cable directly. The onboard light indicates charging |
| Card does not mount | `sd`, `sd_error` and `sd_busy` | Enable `sd` and check again after the mount attempt |
| Installation says backup mismatch | Backup does not match present device contents | Stop; retain old backup and create a new verified backup if intentional |
| Upgrade says partition mismatch | Image/layout not appropriate for this device | Check the documented migrate-layout flow |

## USB transfer rejected

The transfer utility requires muted standby with upload disabled. It requests that state automatically before sending a snapshot or configuration. If the device rejects or times out, inspect status, ensure no active monitor is competing, and confirm compatible firmware. Import must be a valid snapshot under 48 KiB after normalization. Export requires a new output filename. Import and forget need reboot before use.

## Wake and audio diagnosis

Check the board ID and `PIKOO_EXTENSIONS` in `status`. For Audio Board, verify audio and wake readiness, then cold-start it on battery or say “Hi, Pikoo” in standby. Wait for Live. After a disconnect the next wake retries the connection. At idle, run `button check` over USB and press K1 and K2 separately within 15 seconds. `PIKOO_BUTTON` reports conversation and camera transitions (1 for short, 3 for hold) without executing the gestures. Inspect `conversation_key_ready`, `camera_key_ready`, `last_key_action`, `photo_stage` and `confirmation_ready` in status. Use `button check off` to exit early. When USB-C is connected, the battery ON/OFF switch only changes whether the battery is connected. For screen/touch issues, check SKU 30499, orientation and `touch check`. The SPI panel can report ready with the display unplugged. The following wake check is for DualEye.

Test the complete “Hi, Pikoo” phrase in a quiet setting at a natural distance. A short press can distinguish a wake-detection issue from a network/conversation issue. Repeatedly shouting the phrase, changing thresholds blindly or playing synthetic clips does not establish natural wake reliability. Check microphone openings, speaker wiring and final-enclosure acoustics. Sound tests should be explicitly planned; normal desktop checks are silent.

For intermittent gaps, record whether queue underruns, frame-send errors, reconnects or heap pressure occur. A desktop latency number is not the provider latency on your Wi-Fi. Do not claim a fix based only on an eye animation or a successful HTTP request.

## Recovery and escalation

If a reset changes the USB device name, select the new port. Full-Flash restore overwrites configuration and data and belongs to recovery, not routine updating; see [firmware](firmware.md). If problems persist, submit exact reproduction steps and redacted diagnostics with the board and build identity. [FAQ](faq.md) explains expected behavior; [security](../SECURITY.md) covers private reporting.

[Shared activities and local files](storage.md)
