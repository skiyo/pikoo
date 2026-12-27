# Experimental boards and hardware plugins

**English** | [简体中文](hardware-profiles.zh-CN.md) · [Documentation](README.md)

Start with the interaction you want. Choose [Audio Board](audio-board.md) for a camera and touch, [DualEye](dualeye.md) for expressive eyes or [ESP32-S3 Core](local-agent.md) for USB. They share [Agent Core](../firmware/core/README.md). The JSON profile selects wiring, chips and startup defaults. [Check the physical hardware](hardware.md) before installing.

This table describes source builds. The [precompiled round-board ZIP](quick-install.md) uses `--no-wake`. Its omitted detector cannot be enabled with `extension wake on`.

| Board ID | Compiled by default | Default startup | Wiring and evidence |
|---|---|---|---|
| `esp32s3-core` | Core and USB; `--wifi` adds Wi-Fi | Core and USB are available; Wi-Fi requires credentials when included | ESP32-S3, 16 MiB flash, 8 MiB octal PSRAM and native USB |
| `waveshare-dualeye-1.28` | `wifi`, `button`, `audio`, `volume`, `wake`, `display` | All enabled by default; voice needs provisioning and unmute | Non-touch board with BOOT, two GC9A01 panels, ES7210 and ES8311 |
| `waveshare-audio-v1.1` | `wifi`, `button`, `audio`, `volume`, `wake`, `display`, `touch`, `rgb`, `sd`, `camera` | All enabled by default except `sd` and `wake` | TCA9555 K1/K2/K3, SKU 30499 JD9853/AXS5106L, seven WS2812 LEDs and one-bit SDMMC |

Audio Board uses `camera_companion`. DualEye and Core use `companion`. Wiring, service configuration and runtime settings determine [availability](capabilities.md). [Session lifecycle](conversation-lifecycle.md)

Compare the build manifest with `status`, then inspect [available actions](capabilities.md) in muted standby. `extensions` membership, the startup switch and a live probe answer different questions. For controls see [Audio Board](audio-board.md), [DualEye](dualeye.md) and [Core USB](local-agent.md).

## Choose a build

**Why ten extension names but thirteen plugins?** The [plugin catalog](../firmware/plugins/README.md) also describes `body`, `session` and `eyes`. They share other hardware. Audio makes voice actions available, the eyes view enables expressions and `body` reports the controls the board can use. They have no separate `extension` switch.

Activate ESP-IDF 5.5.5 and run from the repository root.

```bash
bash tools/build-device.sh --board esp32s3-core
bash tools/build-device.sh --board esp32s3-core --wifi
bash tools/build-device.sh --board waveshare-dualeye-1.28
bash tools/build-device.sh --board waveshare-audio-v1.1
```

Default output directories are `firmware/build-core`, `firmware/build-dualeye` and `firmware/build-audio`. Set `PIKOO_BUILD_DIR` to keep builds with different plugin selections separate. Wake builds use the model and matching policy.

Choose `--no-wifi`, `--no-button`, `--no-volume`, `--no-display`, `--no-touch`, `--no-audio`, `--no-wake`, `--no-camera`, `--no-rgb` or `--no-sd` to omit a plugin. Removing the display also removes touch and camera. Removing audio also removes wake and volume. Without `--board` the build defaults to DualEye. [Installer](getting-started.md) · [Build script](../tools/build-device.sh)

For an Audio Board build made with `--no-display` or `--no-camera`, pass `--no-live-video` to [the image verifier](../tools/wake_distribution.py). The default check expects the full video build. This option only selects which image to verify.

The Audio Board display plugin targets SKU 30499 with a JD9853 panel and AXS5106L touch. It defaults to 320 × 172 at 90° when there is no saved orientation. Use `rotate 90` or `rotate 270` for landscape and `rotate 0` or `rotate 180` for portrait. An existing orientation setting remains in effect. Check the [physical hardware](hardware.md) first. DualEye supports `rotate 90` and `rotate 270`.

**What to compare on the bench.** The default 224 × 168 display source and the 320 × 240 fallback both feed the same 128 × 96 sender. Validate both with [generated cards](stability.md#sample-check) before attributing a difference to the camera. DualEye and Core do not implement this path.

## Add a board profile

Add a JSON file under [`firmware/boards/`](../firmware/boards/) and build with `--board <id>`. The profile describes `platform`, `buses`, and `devices`, and selects `interaction` and `display_view`. See the [Audio Board profile](../firmware/boards/waveshare-audio-v1.1.json) for a complete example. Keys under `extensions` select default build inputs. A value of `false` keeps the extension compiled but disabled at startup. The current platform baseline is ESP32-S3 with 16 MiB flash, octal PSRAM and native USB.

- Audio Board uses `devices.buttons` with `library`, `camera` and `call`. DualEye uses a single `devices.button` with role `primary`.
- Display configuration covers controller, wiring, panel count, native geometry and default rotation. The current views support a GC9A01 pair and one JD9853 panel. Audio binds ES7210 and ES8311 to their shared buses, and `sdmmc` uses the existing one-bit bus.
- USB `status` reports compiled driver instances and models in `drivers` and shows `interaction_preset` and `display_view`. The same report gives live enablement and readiness. On the Audio Board, the camera's `driver` and `model` are both `ov5640`. Build with `--no-camera` to omit it.

The board ID matches the JSON filename. Control I²C addresses use seven bits. Audio Board `line: 10` means TCA9555 P12. `display_view` selects a supported display layout, rotation controls presentation, and button IDs select input roles. Use the JSON to check wiring and USB status to check what is running.

## Change extensions over USB

Run `python tools/device.py diagnose --port PORT --command status` to inspect `PIKOO_EXTENSIONS`. See [Configuration](configuration.md#plugin-switch-precedence) for status and precedence and the [User guide](usage.md#usb-settings-and-recovery) for switch commands.

Check `drivers.<instance>.driver` and `model`, then `interaction_preset` and `display_view`. Finally check that each capability reports `ready`. The driver inventory describes the compiled instances.

- On DualEye, `display` controls both eye panels. On Audio Board, disabling display suspends touch diagnostics. The SPI driver's `ready` status reports initialization. Verify panel output and orientation on the device.
- Turning off Wi-Fi stops the radio and remote work. USB memory remains available. Turning off audio closes the voice session and suspends wake.
- Turning off volume adjustment leaves the speaker at its current gain.

### Audio Board 1.47-inch display

The `display` switch selects or suspends the display capability. USB status reports `display_panel: jd9853-1.47`, its current dimensions and orientation. The upper right shows Wi-Fi and USB status. A separate red microphone indicates live voice upload. A standalone USB symbol appears when the board detects a USB data host, as reported by `display_usb_host`. Battery-only operation and power-only USB connections leave that spot blank. The USB icon reports a data host. The board’s separate charge LED indicates charging.

On an idle board with the display and touch enabled, open the [raw USB console](firmware.md). Enter one line at a time. The first two display a local sample and a review screen for 15 seconds each. During the review demo, run the last command and tap a control. It reports one contact. Repeat `touch check` for each additional point.

```text
display sample
display review
touch check
```

`PIKOO_TOUCH` reports original sensor coordinates. `PIKOO_SCREEN_TOUCH` gives coordinates in the selected orientation and, on the review test view, the control hit. The landscape viewport is 224 × 168 inside the 320 × 172 screen. The panel accepts a borrowed RGB565 frame with a pixel stride for the duration of a synchronous draw. The camera supplies preview and still frames. The device interaction owns review and confirmation, and the Agent handles vision inference.

## microSD on Audio Board

The Audio Board build includes the `sd` extension by default, initially switched off. Insert a FAT-formatted card, run `extension sd on` and query `status` after the background mount. `PIKOO_EXTENSIONS` reports `sd: ready` and `sd_capacity_bytes` for a mounted card. If mounting fails, check `sd_error`. Run `extension sd on` again after reseating or changing the card to retry. Use `extension sd off` and wait for `sd_busy: false` and `sd_mounted: false` before removing the card.

The plugin mounts at `/sdcard`. Saving requires separate consent. Mount failures never trigger formatting. See [Mounting, consent and safe removal](files.md).

## Bench acceptance

First follow the [User guide](usage.md#try-the-local-tools) to write, read back across a reboot and remove a disposable USB memory item in muted standby. Add checks for the selected hardware.

- **Core:** verify USB and offline memory. A `--wifi` build can test USB text search after networking, device time, reasoning and search are ready. Check its source links.
- **DualEye:** check local wake, BOOT gestures, both panels, volume and individual left/right actions. Record the model policy and image.
  - Check that K3 opens the album in standby and that K2 does nothing there.
  - Hold K1 with a safe subject. After the cue, check speech. With an authorized card, tap K2 and verify that video continues. [Media flow](parallel-vision.md)
  - With no verified panel check that voice remains usable and no video is submitted. [Hardware matrix](stability.md)

Include PCB revision, plugin selection, firmware version and source or binary digest with each [validation result](release.md).

[Waveshare Audio Board v1.1 schematic](https://files.waveshare.com/wiki/ESP32-S3-AUDIO-Board/ESP32-S3-AUDIO-Board_1.1.pdf) · [SKU 30499 specifications](https://docs.waveshare.net/1.47inch_Touch_LCD/)
