# Board profiles and extensions

**English** | [简体中文](hardware-profiles.zh-CN.md)

Every profile runs the same device-side Agent with identity, sessions, reasoning, persistent memory, search and tool execution. The board profile chooses the drivers and interaction defaults.

| Profile | Default hardware and interaction | Artifact |
|---|---|---|
| `waveshare-dualeye-1.28` | Non-touch DualEye board, BOOT button, Live voice, two 240 × 240 round displays and local “Hi, Pikoo” wake | Published 2.0.0 is the earlier DualEye baseline. Build this revision for the new extension settings |
| `waveshare-audio-v1.1` | Waveshare round Audio Board v1.1, K2 button, Live voice, SKU 30499 LCD/touch, RGB ring and optional microSD | Source build or matching GitHub Actions bench ZIP |
| `esp32s3-core` | ESP32-S3 with 16 MiB Flash, 8 MiB octal PSRAM and native USB. USB text and local memory | Source build or matching GitHub Actions bench ZIP |

The Audio Board defaults to button-operated voice. Hold K2 for about one second to start or end a session. The microphone ADC and I²S receive path stay off in standby and start after Live is ready. After a disconnect, hold K2 again once online. A short press is reserved for capture. The current bench firmware has no camera capture, upload or image reasoning. Touch reports raw coordinates for bench checks.

## Choose a build

Activate ESP-IDF 5.5.5 and run from the repository root.

```bash
bash tools/build-device.sh "$PWD/models/hi-pikoo/hi_pikoo.tflite"
bash tools/build-device.sh --board waveshare-audio-v1.1
bash tools/build-device.sh --board esp32s3-core
# Add Wi-Fi to the core profile
bash tools/build-device.sh --board esp32s3-core --wifi
```

The default build directories are `firmware/build-dualeye`, `firmware/build-audio` and `firmware/build-core`. Use `PIKOO_BUILD_DIR` for a separate build directory. Build options include `--no-wifi`, `--no-button`, `--no-volume`, `--no-display`, `--no-touch`, `--no-audio`, `--no-wake`, `--no-rgb` and `--no-sd`. Omitting display also omits touch. Omitting audio also omits wake and adjustable volume. A wake build uses the model and its matching policy. Follow [Quick start](getting-started.md) for checksums, physical board identification, backup and installation.

Panel size, offsets and orientation are profile details. The Audio Board display build targets the 172 × 320 JD9853 panel with AXS5106L touch on SKU 30499. The Audio Board supports `rotate 0` and `rotate 180`. DualEye supports `rotate 90` and `rotate 270`.

## Change extensions over USB

```bash
python tools/device.py diagnose --port PORT --command 'status'
python tools/device.py diagnose --port PORT --command 'extension display off'
python tools/device.py diagnose --port PORT --command 'extension display on'
```

The `PIKOO_EXTENSIONS` response reports `absent`, `disabled`, `ready` or `unavailable`. Wi-Fi can also report `needs_config` or `connecting`. On DualEye, `display` also controls eyes. The supported switches are `wifi`, `audio`, `volume`, `wake`, `display`, `button`, `touch`, `rgb` and `sd` where built in. Settings are saved immediately. Disabling audio closes the voice session and suspends wake. Disabling display suspends touch diagnostics. The SPI panel has no readback in this driver, so `ready` reports driver initialization. Check the screen in person.

`extension wifi off` stops the radio and remote work. USB local memory still works. `extension volume off` disables gain adjustments while the speaker keeps its current gain. Live, LLM and Search are part of the Agent on every profile.

## microSD on Audio Board

The Audio Board build includes the `sd` extension by default, initially switched off. Insert a FAT-formatted card, run `extension sd on` and query `status` after the background mount. `PIKOO_EXTENSIONS` reports `sd: ready` and `sd_capacity_bytes` for a mounted card. If mounting fails, check `sd_error`. Run `extension sd on` again after reseating or changing the card to retry. Use `extension sd off` and wait for `sd_busy: false` and `sd_mounted: false` before removing the card.

The extension mounts at `/sdcard`. This revision checks the card and filesystem without creating or reading user files. It never formats a card on mount failure. Agent memory and credentials stay in on-board Flash. The SD driver has no Agent file tool.

## Bench acceptance

- On any profile, enter USB muted standby and add a disposable item with `agent memory {"group":"memory","operation":"add","entry":"bench test"}`. Reboot, enter muted standby and read it with the `list` operation. Remove the item with `remove` when done. Local memory needs no service configuration.
- In muted standby, send `agent ask Search for a current fact and cite a source` after Wi-Fi, device time, reasoning and search are configured. Check the source. With search disabled, the provider is skipped and the reasoning tool receives `search_unavailable`. An offline text request returns unavailable.
- On Audio Board, use `display sample` to view a 4:3 test pattern with a circle and `touch check` to read one touch. Compare `captured_samples` in two idle `status` responses. Hold K2 to start and end voice, repeat with the screen disabled, and verify that disconnect stops capture. With a test microSD, verify mount, capacity, disable, re-enable and a missing-card failure.
- On DualEye, check local wake, BOOT gestures, the display and the same memory/search tasks. Record the physical board revision and firmware source or hash. The bench ZIP records build and layout checks, with hardware verification marked pending.

[Waveshare Audio Board v1.1 schematic](https://files.waveshare.com/wiki/ESP32-S3-AUDIO-Board/ESP32-S3-AUDIO-Board_1.1.pdf) · [SKU 30499 specifications](https://docs.waveshare.net/1.47inch_Touch_LCD/)
