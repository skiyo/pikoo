# Using Pikoo

**English** | [简体中文](usage.zh-CN.md)

## Choose the controls for your board

- **Audio Board** Hold K1 to open the camera, press to capture and press again to send. Press K2 or say “Hi, Pikoo” to talk. Cold power-on also starts a call. Wait for ringback, the connection cue and the Live greeting. Hold K2 to exit. Live says goodbye after 30 quiet seconds. Send USB `unmute` after manual mute. [Lifecycle](conversation-lifecycle.md)
- **Core only:** Use USB `agent memory` while muted for local data and `agent ask` for configured reasoning and search. See [Board profiles](hardware-profiles.md).
- **DualEye:** Use the wake phrase and BOOT controls below.

## DualEye wake and BOOT controls

With valid configuration and an unmuted device, say **“Hi, Pikoo”**. Wake detection runs locally; wait for the greeting before asking a question. Network availability and provider response time affect readiness. The default language is English; `agent.language: "zh-CN"` selects Chinese without changing the wake phrase.

| Control | Effect |
|---|---|
| BOOT short press | Wake from standby; stop an active answer |
| BOOT double press | End the conversation and clear short-term context |
| BOOT hold | Toggle microphone mute |
| RESET | Restart with saved configuration and stored data |
| Spoken interruption | Cancel the current work and queued speech when recognized |
| Farewell | Finish goodbye playback and return to local standby |

Natural-language recognition is probabilistic. Use BOOT or USB `stop`/`end` when an immediate explicit action is needed. Mute clears playback and closes the session. Inactive DualEye sessions close after 60 seconds. Audio Board enters local standby after 30 seconds of quiet. Explicit End clears recent context; ordinary idle sleep retains bounded context.

## Try the local tools

Use USB muted standby to verify offline explicit memory on any profile. Close other serial monitors and substitute a disposable item currently absent from the device. Re-list ports after the reboot if needed.

```sh
python tools/device.py diagnose --port PORT --command mute
python tools/device.py diagnose --port PORT --command 'agent memory {"group":"memory","operation":"add","entry":"bench-check-01"}'
python tools/local-agent-usb.py --port PORT reboot
python tools/device.py diagnose --port PORT --command mute
python tools/device.py diagnose --port PORT --command 'agent memory {"group":"memory","operation":"list"}'
python tools/device.py diagnose --port PORT --command 'agent memory {"group":"memory","operation":"remove","entry":"bench-check-01"}'
python tools/device.py diagnose --port PORT --command 'agent memory {"group":"memory","operation":"list"}'
```

Check the `PIKOO_AGENT_MEMORY` receipts for the item in the first post-reboot list and its absence after removal.

Once Wi-Fi, device time and LLM are ready, send a USB text request in muted standby. Search also requires a configured Search service. Check the content and sources in `PIKOO_AGENT_REPLY`.

```sh
python tools/device.py diagnose --port PORT --command 'agent ask Find the official Espressif ESP-IDF repository and cite the source'
```

In voice, try “add apples to the shopping list,” “read the list,” or “remember that I prefer short answers.” Read back before retrying after a network error. Committed changes remain stored, and clearing a whole group requires confirmation. See the [Tool contract](family-tools.md).

## Voice and DualEye display commands

Use volume and session commands on either voice-enabled board. Audio Board can also adjust the brightness of its single panel when ready. The eye commands apply to DualEye. Volume and brightness change and persist only on explicit requests; expressions, blinks and gaze are temporary.

| Command | Actual behavior |
|---|---|
| “Turn your volume up / down a little” | Increase / decrease codec gain by 3 dB; report limits honestly |
| “Set volume to fifty percent” | Set the control scale to 50%, equivalent to −25 dB gain |
| “Make your eyes brighter / dimmer” | Adjust both backlights by 10 percentage points |
| “Turn your eye backlights off” | Set brightness to zero without changing microphone or session state |
| “Smile / look curious / look sleepy” | Hold the expression for 3 seconds, then restore the conversation expression |
| “Blink / wink your left eye / wink your right eye” | One binocular or single-eye action, about 350 ms |
| “Look left / right / forward” | Change rendered gaze for 2 seconds, then restore it |
| “Stop speaking” | Stop playback and cancel the current reply, remaining available |
| “Go to sleep” | End the conversation, close the eyes and return to local wake standby |
| “Turn off your microphone” | Disable capture; restore with USB `unmute` or DualEye BOOT hold |

Directions follow the view of a person facing the screens. Explicit expression and gaze durations are limited to 10 seconds; a new action replaces the same channel. Requested actions override natural expressions, while microphone-off, connection and error states remain visible. A smile changes only the eyes; explicitly request laughter for sound. The displays are not cameras, and gaze does not imply seeing an object.

Codec gain ranges from −50 to 0 dB; 0 dB is the highest setting, not mute. The percentage is a control scale, not a sound-pressure ratio or dB SPL measurement. New devices start at −24 dB; upgrades retain existing preferences. Backlight brightness ranges from 0 to 100%. With the lights off, wake Pikoo and request “set eye brightness to one hundred percent”. Reducing volume or brightness does not disable the microphone.

## USB settings and recovery

When voice services are unavailable, use USB to query actual state or restore brightness:

```sh
python tools/body.py --port PORT body_get_state
python tools/body.py --port PORT body_set_audio '{"gain_db":-24}'
python tools/body.py --port PORT body_set_display '{"percent":100}'
python tools/device.py diagnose --port PORT --command 'unmute'
python tools/device.py diagnose --port PORT --command 'rotate 90'
```

DualEye orientation supports `rotate 90` and `rotate 270`. Same-layout upgrades retain volume, brightness and mounting orientation. Rotation calibrates the installation; everyday left/right commands move only the gaze. USB and voice share the body executor; see the [tool contract](family-tools.md) for interfaces and receipts.

For screen or ring checks, read `drivers` and `display_view` in `status`. The JD9853 USB icon corresponds to `display_usb_host` and appears for a USB data host. A power-only cable can keep the board running. The separate onboard light indicates charging. [Panel and touch checks](hardware-profiles.md#audio-board-147-inch-display)

### Change plugin switches

```sh
python tools/device.py diagnose --port PORT --command 'extension volume off'
python tools/device.py diagnose --port PORT --command 'extension volume on'
python tools/device.py diagnose --port PORT --command 'extension volume default'
python tools/device.py diagnose --port PORT --command status
```

Replace `volume` with an ID included in your firmware. Turning off volume adjustment leaves the current gain in effect. Follow the [microSD instructions](hardware-profiles.md#microsd-on-audio-board) before removing a card. See [Configuration](configuration.md#plugin-switch-precedence) for precedence.

### Audio Board status ring

The seven LEDs breathe warm white while the 1.47-inch screen is lit and Pikoo is idle. Ice blue indicates a voice connection or actual playback, and mint green indicates microphone capture. If the microphone stays on during playback, two green LEDs stay visible alongside the blue. Lilac indicates a delegated Agent task in progress. One amber pulse confirms muting, and two flag a failed operation. The separate charging indicator follows the battery charger. At low brightness, the ring refreshes every 4 ms and alternates adjacent values across the LEDs to smooth the fade.

Use `rgb status` over USB to read the current effect, actual capture and preview flags, and the last RGB frame. While idle, `rgb test colors` plays red, green and blue and then lights each LED in sequence. Other samples include `rgb test listening`, `rgb test speaking`, `rgb test preview`, `rgb test shutter`, `rgb test review` and `rgb test sending`. Samples stop in five seconds, at the start of a real operation, or with `rgb test off`. They control the ring only. The preview, shutter and submission indications follow the current camera operation. `extension rgb off` turns the ring off, including its microphone indicator.

## Everyday expectations

Pikoo needs network model services for conversation. Local wake and stored data do not turn the ESP into an offline language model. Search is built in and needs a configured provider; webpage reading is offered only with configured Tavily extraction. Audio/text sent during an active session is processed by your providers. Use explicit memory instructions and back up useful lists through USB.

[FAQ](faq.md) · [Troubleshooting](troubleshooting.md) · [Backup](firmware.md)

## Camera

Hold for one second. A short press acts on release. Chat starts with the camera closed.

| State | Press K1 | Hold K1 | Press K2 |
|---|---|---|---|
| Standby or chat | Show camera hint | Open preview | Wake, cancel connection, interrupt playback or refresh the listening timer |
| Preview | Capture after the first displayed frame | Close preview | Add voice to standalone preview |
| Review | Confirm send | Return to preview | Cancel |
| Analyzing | Cancel | Close camera | Cancel |
| Answer | Return to preview | Close camera and keep chat | Interrupt and listen |

The top right of the 1.47-inch landscape display shows the agent name, network and USB data connection. A centered waveform follows the audio level while listening or speaking. The viewfinder and review keep the picture on the left and the controls in the rightmost 92 pixels. Touching the picture does nothing. Answers appear below the status area.

Tap the white shutter on the right to capture or the cross to close. During review, tap the cross to cancel, the arrow to retake or the green check to send. The clock below the check shows seconds remaining. Wait 600 ms after the photo is fully drawn before a new K1 press. A chord cannot send. Hold K2 to exit anywhere. Preview and review each expire after 30 seconds. Cancel returns to standby for standalone photos or resumes the previous chat. Analysis times out after 25 seconds. A failed send retains the image for fresh confirmation.

Preview uses a 320 × 240 frame at up to 5 fps in landscape. Capture tries 1024 × 768 first and can fall back to 640 × 480 before review. The reviewed JPEG is the exact file sent and it is limited to 256 KiB. It stays in RAM and does not require a microSD card. The firmware uses a recent question about the image if one was recognized before capture. Otherwise it asks the model for a short description. Wi-Fi and an image-capable Responses model in `llm` are needed for Send.

The device probes the camera on first capture or preview. Use USB `status` to inspect `photo_stage`, `camera_error`, and frame/capture/confirmation counters. Use `extension camera off` to disable the built-in camera. `default` restores the configured startup choice. [Lifecycle](conversation-lifecycle.md)

## Agent 3.0 voice controls

During chat, say “open the camera” for local preview. “Take a photo” or “read this page” waits for a stable frame, gates the microphone and captures locally. Wait 600 ms after review appears, then tap K1 or confirm on screen to send. Hold K1 to retake or tap K2 to cancel. Review expires after 30 seconds. Failed sends require fresh confirmation. Photos are never saved to microSD. “Turn off the screen” keeps chat, “go to sleep” enters standby and “stop talking” interrupts playback. Power off requires the physical switch.
