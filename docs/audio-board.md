# Audio Board v1.1 · Controls and status

**English** | [简体中文](audio-board.zh-CN.md) · [Documentation](README.md)

> **Experimental build privacy notice** — On the Audio Board built with `--live-video`, holding K1 dials and starts the camera. Live receives video once connected. Charges may apply. Hold K3 in standby for the album. See [video controls and test limits](camera.md#live-12-transport-experiment). The regular controls below apply to the default build.

Use this board for a [reading activity](agent.md) or a voice session. K1 controls Live, K2 controls the camera and K3 confirms a single action. The [`camera_companion` profile](../firmware/boards/waveshare-audio-v1.1.json) pairs an OV5640 with the 1.47-inch SKU 30499 rear touch display. It uses [`camera`](../firmware/plugins/camera/SKILL.md), [`display`](../firmware/plugins/display/SKILL.md) and [`touch`](../firmware/plugins/touch/SKILL.md) for local review. A card is optional.

[Check wiring](hardware.md) → [Install the matching firmware](getting-started.md) → [Try a photo without sending](camera.md)

[Audio Board diagnostics and acceptance](stability.md)

## Start a conversation

1. [Configure Wi-Fi, Live and LLM](configuration.md) for voice tasks. Set `agent.language` to `zh-CN` for Chinese. Start at low volume. The factory gain is −6 dB before any configured limit.
2. Leave the switch ON. All resets lead to standby. Hold K1 for one second and release. Wait for ringback, the connection cue and the end of the Live greeting. Then speak.
3. Ask “What is your current volume?” Compare with [the device state](capabilities.md). If there is no greeting, check mute, connectivity and service settings. In muted standby send `unmute` via USB to resume voice.

| Control | During normal use |
|---|---|
| ON/OFF | Physical battery power. USB can keep the board powered when switched OFF. |
| Hold K1 for 1 s | Toggle Live. During connection this cancels. During a call it ends voice immediately. |
| Hold K2 for 1 s | Open or close the camera independently. |
| Hold K1 + K2 for 3 s in standby | [Set up Wi-Fi by phone](configuration.md#wifi-setup). Hold K2 for 1 s to exit. |
| Tap K3 | Take one picture, then [review](camera.md) and tap ✓ or press K3 again to send. In Files, confirm only the displayed action. |

Short K1/K2 presses and a K3 hold of one second do nothing. A hold fires once. Release all keys after boot, a chord or a read fault. [Live says goodbye](conversation-lifecycle.md) after 20 quiet seconds even in preview or review. A confirmed analysis defers the timer until narration drains.

## Buttons change with the screen

In standalone use, opening the camera leaves Wi-Fi and the microphone off. Sending can incur charges. [When the microphone opens](parallel-vision.md)

| Page | Hold K1 | Hold K2 | Tap K3 | Touch |
|---|---|---|---|---|
| Standby | Talk | Preview | Ignore | Screen asleep |
| Call | Hang up | Preview | Ignore | No image confirmation |
| Preview | Toggle voice | Close | Capture a visible frame | White shutter or album |
| Capturing | Toggle voice | Cancel and close | Ignore | Wait for review |
| Review | Toggle voice | Discard and close | Confirm analysis | Tap ✓ to analyze or the arrow to retake |
| Sending | Toggle voice | Cancel and close | Ignore | × returns to review |
| Answer | Toggle voice | Close | Ignore | Tap camera to continue |
| Album | Toggle voice | Exit | Confirm only on a new prompt | Tap a thumbnail or swipe |
| Library | Exit and talk | Exit | Only on a new permission, reading or deletion prompt | Browse, turn pages, choose or cancel |
| Reading | Stop reading | Stop and exit | Ignore | × stops playback |

Wait for the review page to finish drawing and another 600 ms before a fresh gesture. Read the title before confirming a file operation. See [photo states](camera.md) and [library controls](files.md).

## If a module is missing

| Condition | Expected fallback to test |
|---|---|
| No display, with or without camera | Keep voice, K1 and ring where available. Block photo saving and upload. No on-screen library. |
| No camera | Probe on demand. Keep voice and available display functions. |
| Touch read failure | Discard unreliable gestures. K3 confirmation requires a verified module and complete current frame. |
| SD absent or off | Keep SQLite, voice and confirmed vision. No file saving. |
| Wake detector unavailable | Hold K1. Test mic and speaker failures separately. |

## Screen, touch and status ring

The centered waveform follows listening or playback level. The USB icon means a data host was detected. Check the charging LED for battery charging. For orientation and touch diagnostics see [Display checks](hardware-profiles.md#audio-board-147-inch-display).

The ring parks during standby, including still review, results and album browsing without an active call. Ice blue indicates a voice connection or actual playback, and mint green indicates microphone capture. If the microphone stays on during playback, two green LEDs stay visible alongside the blue. Lilac indicates a delegated Agent task in progress. One amber pulse confirms muting, and two flag a failed operation. The separate charging indicator follows the battery charger. At low brightness, the ring refreshes every 4 ms and alternates adjacent values across the LEDs to smooth the fade.

Use `rgb status` over USB to read the current effect, actual capture and preview flags, and the last RGB frame. While idle, `rgb test colors` plays red, green and blue and then lights each LED in sequence. Other samples include `rgb test listening`, `rgb test speaking`, `rgb test preview`, `rgb test shutter`, `rgb test review` and `rgb test sending`. Samples stop in five seconds, at the start of a real operation, or with `rgb test off`. They control the ring only. The preview, shutter and submission indications follow the current camera operation. `extension rgb off` turns the ring off, including its microphone indicator.

“Turn off the idle light” controls decoration through `rgb_control`. Active microphone, preview and sending indicators take priority. For `rgb status` and `button check` use the [raw USB console](firmware.md).

## Optional microSD

The `sd` plugin is compiled in but starts disabled. [Mount and unmount](hardware-profiles.md#microsd-on-audio-board) with `extension sd on` and `extension sd off`. Wait for both `sd_busy` and `sd_mounted` to be false before removal. An unmounted card may still be inserted. Memory stays in Flash. Successful analysis triggers an automatic save on an authorized card.

[Camera controls](camera.md) · [Troubleshooting](troubleshooting.md) · [Everyday tasks](usage.md)

[Shared activities and local files](storage.md)

## Battery standby

USB `extension wake default` uses the configured startup default. With the stock profile this is off. An explicit saved override takes precedence. Use `extension wake off` for a button-only setup or `extension wake on` for continuous local detection. Mute is a separate capture gate.

With the camera and files closed and all work finished, Wi-Fi stops, the panel sleeps, the ring drains black and audio clocks stop. The board scans all three TCA9555 inputs every 50 ms, then every 5 ms during a press or active use. It uses 25 ms debounce. Dynamic scaling spans 40–240 MHz. Automatic light sleep retains RAM between polls. USB host attachment blocks automatic sleep for maintenance. Long preview sessions still consume power.

[Power readings](usb.md) · [Measure on battery](stability.md)
