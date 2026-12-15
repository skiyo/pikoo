# Audio Board v1.1 · Controls and status

**English** | [简体中文](audio-board.zh-CN.md) · [Documentation](README.md)

Use this board for a [reading activity](agent.md) or a voice session. K2 manages conversation. K1 manages the camera. The [`camera_companion` profile](../firmware/boards/waveshare-audio-v1.1.json) pairs an OV5640 with the 1.47-inch SKU 30499 rear touch display. It uses [`camera`](../firmware/plugins/camera/SKILL.md), [`display`](../firmware/plugins/display/SKILL.md) and [`touch`](../firmware/plugins/touch/SKILL.md) for local review. A card is optional.

[Check wiring](hardware.md) → [Install the matching firmware](getting-started.md) → [Try a photo without sending](camera.md)

[Audio Board diagnostics and acceptance](stability.md)

## Start a conversation

1. [Configure Wi-Fi, Live and LLM](configuration.md) for voice tasks. Set `agent.language` to `zh-CN` for Chinese. Start at low volume. The factory gain is −6 dB before any configured limit.
2. On battery, switch ON from a cold start. In standby, press K2 or say “Hi, Pikoo”. Wait for ringback, the connection cue and the end of the Live greeting. Then speak.
3. Ask “What is your current volume?” Compare with [the device state](capabilities.md). If there is no greeting, check mute, connectivity and service settings. In muted standby send `unmute` via USB to resume voice.

| Control | During normal use |
|---|---|
| ON/OFF | Physical battery power. USB can keep the board powered when switched OFF. |
| Press K2 | Start chat, cancel connection, interrupt speech or renew the listening timer depending on state |
| Hold K2 | End voice. Leave the camera open and keep any pending analysis on screen. |
| Hold K1, then press K1 | Open local preview, then capture after the first frame. [Review the image](camera.md) before sending. |

With the camera closed, 20 seconds of inactivity and no pending work can trigger farewell. While the camera stays open, an existing call can keep streaming audio and incurring charges. Closing it restarts the timer. In ordinary standby the screen, ring and Wi-Fi turn off. Local wake remains available unless muted or disabled. [Session timing](conversation-lifecycle.md)

## Buttons change with the screen

In standalone camera mode, local wake detection pauses. Press K2 briefly if you want to speak. During automatic voice preparation for a photo, this can start listening before the result is read. Hold K2 to end voice only. [When the microphone opens](parallel-vision.md)

| State | K1 | K2 | Touch |
|---|---|---|---|
| Standby | Short opens files when SD and touch are enabled. Hold for preview. | Short starts a call when unmuted. | Check the displayed page first. |
| Calling or chatting | Hold for preview when available. | Cancel connection, interrupt or renew listening. Hold to end. | No photo consent here. |
| Viewfinder | Short captures a visible frame. Hold closes. | Short can add voice. | Shutter or ×. |
| Photo review | Fresh press sends after 600 ms. Hold to retake. | Start or interrupt voice. | Save locally, retake, discard or separately send. |
| Analyzing | Press to stop and review. Hold to close. | Start or interrupt voice. | Tap × to stop and review. |
| Answer | Press for preview. Hold to close. | Start or interrupt voice. | Use K1. |
| File browser | Short confirms the displayed permission, deletion or reading prompt. Hold acts as ×. | Exit with K2 when unmuted. | Select, page, open or cancel. |
| Reading aloud | Hold for ×. | Stop reading. | × stops further playback. |

Wait for the review page to finish drawing and another 600 ms before a fresh gesture. Read the title before confirming a file operation. See [photo states](camera.md) and [library controls](files.md).

## If a module is missing

| Condition | Expected fallback to test |
|---|---|
| No display, with or without camera | Keep voice, K2 and ring where available. Block photo saving and upload. No on-screen library. |
| No camera | Probe on demand. Keep voice and available display functions. |
| Touch read failure | Discard unreliable gestures. K1 confirmation requires a verified module and complete current frame. |
| SD absent or off | Keep SQLite, voice and confirmed vision. No file saving. |
| Wake detector unavailable | Use K2. Test mic and speaker failures separately. |

## Screen, touch and status ring

The centered waveform follows listening or playback level. The USB icon means a data host was detected. Check the charging LED for battery charging. For orientation and touch diagnostics see [Display checks](hardware-profiles.md#audio-board-147-inch-display).

The seven LEDs breathe warm white while the 1.47-inch screen is lit and Pikoo is idle. Ice blue indicates a voice connection or actual playback, and mint green indicates microphone capture. If the microphone stays on during playback, two green LEDs stay visible alongside the blue. Lilac indicates a delegated Agent task in progress. One amber pulse confirms muting, and two flag a failed operation. The separate charging indicator follows the battery charger. At low brightness, the ring refreshes every 4 ms and alternates adjacent values across the LEDs to smooth the fade.

Use `rgb status` over USB to read the current effect, actual capture and preview flags, and the last RGB frame. While idle, `rgb test colors` plays red, green and blue and then lights each LED in sequence. Other samples include `rgb test listening`, `rgb test speaking`, `rgb test preview`, `rgb test shutter`, `rgb test review` and `rgb test sending`. Samples stop in five seconds, at the start of a real operation, or with `rgb test off`. They control the ring only. The preview, shutter and submission indications follow the current camera operation. `extension rgb off` turns the ring off, including its microphone indicator.

“Turn off the idle light” controls decoration through `rgb_control`. Active microphone, preview and sending indicators take priority. For `rgb status` and `button check` use the [raw USB console](firmware.md).

## Optional microSD

The `sd` plugin is compiled in but starts disabled. [Mount and unmount](hardware-profiles.md#microsd-on-audio-board) with `extension sd on` and `extension sd off`. Wait for both `sd_busy` and `sd_mounted` to be false before removal. An unmounted card may still be inserted. Memory stays in Flash. Photo saving is optional.

[Camera controls](camera.md) · [Troubleshooting](troubleshooting.md) · [Everyday tasks](usage.md)

[Shared activities and local files](storage.md)
