# Board profiles and extensions

**English** | [简体中文](hardware-profiles.zh-CN.md)

Every profile runs the same Agent. The board profile selects the peripherals and their default plugins. Actual capability depends on the attached hardware, runtime switches and configured services. See [Architecture](architecture.md) and [Hardware](hardware.md).

| Profile | Hardware plugins built by default | Requirements | Verification scope |
|---|---|---|---|
| `esp32s3-core` | Core firmware and USB console. Use `--wifi` to add Wi-Fi | ESP32-S3 with 16 MiB Flash, 8 MiB octal PSRAM and native USB. Local memory is available over USB | Software checks and firmware build. Check the bench artifact manifest for hardware status |
| `waveshare-dualeye-1.28` | Wi-Fi, BOOT button, audio, volume, local wake and DualEye display | Waveshare non-touch board, two 240 × 240 round displays, and a matching model and policy for wake. Voice needs network access and Live | Historical voice and body-control results apply to the named images |
| `waveshare-audio-v1.1` | Wi-Fi, K2, audio, volume, single display, touch, RGB and microSD. microSD starts disabled | Check PCB revision, speaker and optional panel SKU. K2 hold-to-start voice needs network access and Live | The headless SDK bench image passed volume, setting precedence, offline memory and microSD tests. Screen, touch and live-provider tests remain pending |

Use the commit and manifest for each source build or GitHub Actions bench package. The published 2.0.0 Release covers the earlier DualEye baseline. See [Verification and publishing](release.md#read-evidence-by-environment) for the evidence and artifact index.

Audio Board starts capture when the voice session is ready. In standby the microphone ADC and I²S receive path are off. A short K2 press currently shows that the camera is unavailable. Capture, preview, confirmed upload and image reasoning are on the roadmap.

## Choose a build

Activate ESP-IDF 5.5.5 and run from the repository root.

```bash
bash tools/build-device.sh --board esp32s3-core
bash tools/build-device.sh --board esp32s3-core --wifi
bash tools/build-device.sh --board waveshare-dualeye-1.28 "$PWD/models/hi-pikoo/hi_pikoo.tflite"
bash tools/build-device.sh --board waveshare-audio-v1.1
```

Default output directories are `firmware/build-core`, `firmware/build-dualeye` and `firmware/build-audio`. Set `PIKOO_BUILD_DIR` to keep builds with different plugin selections separate. Wake builds use the model and matching policy.

Use `--no-wifi`, `--no-button`, `--no-volume`, `--no-display`, `--no-touch`, `--no-audio`, `--no-wake`, `--no-rgb` or `--no-sd` to omit a plugin. `--no-display` also omits touch. `--no-audio` also omits wake and volume adjustment. The default board without `--board` is DualEye. See [Quick start](getting-started.md) for installation and artifact verification.

The Audio Board display plugin targets SKU 30499 with a JD9853 panel and AXS5106L touch. It defaults to 320 × 172 at 90° when there is no saved orientation. Use `rotate 90` or `rotate 270` for landscape and `rotate 0` or `rotate 180` for portrait. An existing orientation setting remains in effect. Check the [physical hardware](hardware.md) first. DualEye supports `rotate 90` and `rotate 270`.

## Change extensions over USB

Run `python tools/device.py diagnose --port PORT --command status` to inspect `PIKOO_EXTENSIONS`. See [Configuration](configuration.md#plugin-switch-precedence) for status and precedence and the [User guide](usage.md#usb-settings-and-recovery) for switch commands.

- On DualEye, `display` controls both eye panels. On Audio Board, disabling display suspends touch diagnostics. The SPI driver's `ready` status reports initialization. Verify panel output and orientation on the device.
- Turning off Wi-Fi stops the radio and remote work. USB memory remains available. Turning off audio closes the voice session and suspends wake.
- Turning off volume adjustment leaves the speaker at its current gain.

### Audio Board 1.47-inch display

The `display` switch selects or suspends the display capability. USB status reports `display_panel: jd9853-1.47`, its current dimensions and orientation. The upper-right badge uses larger Latin text for the configured Agent name and larger Wi-Fi bars. A plug inside the battery outline indicates a detected USB data host, which also appears in `display_usb_host`. Without a host, unknown battery level appears as a dash in the battery outline. The board’s separate charge LED indicates charging. A power-only cable or charger does not report a USB host.

Use the following USB diagnostics to inspect the layout. The two display commands show a local test pattern for 15 seconds. The review controls indicate positions for future camera actions. These commands display local patterns and report touch coordinates.

```sh
python tools/device.py diagnose --port PORT --command 'display sample'
python tools/device.py diagnose --port PORT --command 'display review'
python tools/device.py diagnose --port PORT --command 'touch check'
```

`PIKOO_TOUCH` reports original sensor coordinates. `PIKOO_SCREEN_TOUCH` gives coordinates in the selected orientation and, on the review test view, the control hit. The landscape viewport is 224 × 168 inside the 320 × 172 screen. The panel accepts a borrowed RGB565 frame with a pixel stride for the duration of a synchronous draw. A separate camera extension can provide preview or still frames and own capture, file storage, confirmation and upload.

## microSD on Audio Board

The Audio Board build includes the `sd` extension by default, initially switched off. Insert a FAT-formatted card, run `extension sd on` and query `status` after the background mount. `PIKOO_EXTENSIONS` reports `sd: ready` and `sd_capacity_bytes` for a mounted card. If mounting fails, check `sd_error`. Run `extension sd on` again after reseating or changing the card to retry. Use `extension sd off` and wait for `sd_busy: false` and `sd_mounted: false` before removing the card.

The extension mounts at `/sdcard`. This revision checks the card and filesystem without creating or reading user files. It never formats a card on mount failure. Agent memory and credentials stay in on-board Flash. The SD driver has no Agent file tool.

## Bench acceptance

First follow the [User guide](usage.md#try-the-local-tools) to write, read back across a reboot and remove a disposable USB memory item in muted standby. Add checks for the selected hardware.

- **Core:** verify USB and offline memory. A `--wifi` build can test USB text search after networking, device time, reasoning and search are ready. Check its source links.
- **DualEye:** check local wake, BOOT gestures, both panels, volume and individual left/right actions. Record the model policy and image.
- **Audio Board:** compare `captured_samples` and `upload` across two standby status reads. Verify K2 hold to start and end, voice with display disabled, capture stopping on disconnect, the `display sample` image and `touch check` coordinates separately. Use a test card for mount, unmount, recovery and missing-card errors.

Associate results with PCB revision, plugin selection and firmware version plus source commit or binary digest. See [Hardware and build records](release.md#hardware-and-build-records).

[Waveshare Audio Board v1.1 schematic](https://files.waveshare.com/wiki/ESP32-S3-AUDIO-Board/ESP32-S3-AUDIO-Board_1.1.pdf) · [SKU 30499 specifications](https://docs.waveshare.net/1.47inch_Touch_LCD/)
