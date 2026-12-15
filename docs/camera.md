# Camera and vision · Audio Board

**English** | [简体中文](camera.zh-CN.md) · [Documentation](README.md)

**Practice discarding a photo first.** Choose a card with one word and no personal details. From standby, hold K1 until the preview moves. Press K1 to capture, review the whole picture together and tap × to discard. Opening the viewfinder from standby starts neither Wi-Fi nor a voice call. [Hardware requirements](audio-board.md)

For voice questions, set up Live and a [vision-capable Responses endpoint](configuration.md#pick-the-services-for-a-task). The [camera Skill](../firmware/plugins/camera/SKILL.md) guides preview and capture. The on-device review controls decide whether a picture leaves the board.

## From a question to an answer

1. During chat say “open the camera” to preview, or “read this page” to request capture. A voice shutter waits for a visible, stable frame. **An existing call keeps its microphone active** through capture, review and analysis. Watch for the red microphone on the camera screen. The shutter uses visual feedback.
2. Inspect the exact image. After the image has been fully visible for 600 ms, press K1 again or tap the green check. **Voice, model calls and USB cannot confirm upload.**
3. Keep talking during analysis. The vision model gets the confirmed JPEG and the relevant question. The answer appears on screen. Pikoo waits for a break in the conversation to pass a short observation to Live for speech and follow-up. Ask for another photo if a detail is missing.
4. From standalone preview, confirming analysis can start **two billable services**. After Wi-Fi and clock setup, vision runs alongside Live setup. There is no greeting. Live gets generated silence until the answer plays and drains. If Live fails, read the answer on screen. If analysis fails, the new voice connection closes and the photo stays available for a fresh confirmation.

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Preview : Hold K1 or request preview
    Preview --> Capture : Visible frame and shutter
    Capture --> Review : JPEG displayed
    Review --> Preview : Retake
    Review --> Saving : New local save gesture
    Saving --> Review : Check result before optional analysis
    Review --> Sending : Fresh K1 press or touch confirmation
    Sending --> Review : Stop, failure or timeout
    Sending --> Answer : Vision result
    Review --> Idle : Discard
    Preview --> Idle : Close
    Sending --> Idle : Hold K1
    Answer --> Preview : Press K1
    Answer --> Idle : Close camera
```

## Controls and time limits

Hold for one second. A short press acts on release. **Hold K2 to end voice only.** The camera stays open. A pending result can still appear on screen. Start voice yourself to allow speech again.

| State | Press K1 | Hold K1 | Press K2 |
|---|---|---|---|
| Standby or chat | Open library in standby with SD enabled, otherwise show camera hint | Open preview | Wake, cancel connection, interrupt playback or refresh the listening timer |
| Preview | Capture after the first displayed frame | Close preview | Start or interrupt voice |
| Review | Confirm send | Return to preview | Start or interrupt voice |
| Analyzing | Stop and return to review (or tap ×) | Close camera | Start or interrupt voice |
| Answer | Return to preview | Close camera and keep chat | Start or interrupt voice |

The top right of the 1.47-inch landscape display shows the agent name, network and USB data connection. A centered waveform follows the audio level while listening or speaking. The viewfinder and review keep the picture on the left and the controls in the rightmost 92 pixels. Touching the picture does nothing. Answers appear below the status area.

Tap the white shutter on the right to capture or the cross to close. During review, tap the cross to cancel, the arrow to retake, save to keep a local copy, or the green check to send. Saving and sending each need a fresh gesture after the 600 ms review guard. A chord cannot send.

**Preview, review and the answer have no viewing timer.** Close the camera manually. While it is open the 45-second idle farewell is paused, so Live charges can continue. Closing the camera starts a fresh idle interval. A network failure or provider limit can still end voice.

Fault limits are 6 seconds without a usable preview, 18 seconds for capture, 20 seconds for Wi-Fi and clock setup, 20 seconds for Live setup and 25 seconds for vision after dispatch. A speech attempt has 15 seconds to play and drain. These independent limits overlap. A failed or stopped send requires a new confirmation. The device never automatically resends a JPEG.

Preview targets up to 15 fps at 320 × 240. The display refreshes just the picture while the controls stay unchanged. Actual speed depends on exposure, decoding and panel transfers. Capture tries 1024 × 768 first and can fall back to 640 × 480 before review. The reviewed JPEG is the exact file sent and it is limited to 256 KiB. Unsaved photos stay in RAM. Analysis works without a card. The firmware uses a recent question about the image if one was recognized before capture. Otherwise it asks the model for a short description. Wi-Fi and an image-capable Responses model in `llm` are needed for Send.

The device probes the camera on first capture or preview. Use USB `status` to inspect `photo_stage`, `camera_error`, and capture and confirmation counters. During steady preview, divide the change in `camera_display_frames` by the elapsed seconds for the LCD update rate. Compare with `camera_preview_frames` (decoded), `camera_decode_us` (last decode in microseconds) and `camera_preview_latency_ms` (decode completion to display transfer completion in milliseconds). Use `extension camera off` to disable the built-in camera. `default` restores the configured startup choice. [Lifecycle](conversation-lifecycle.md)

## If something goes wrong

`not_probed` means the device can attempt to open the camera. Confirm a visible frame before calling preview successful. A fully displayed review confirms capture. A service receipt alone cannot prove playback. A failed send requires another physical confirmation. Cancel stops further processing but cannot recall bytes already transmitted.

[Diagnose the display or camera](troubleshooting.md) · [Photo state machine](../firmware/plugins/interaction/photo_flow.hpp) · [Data flow](../SECURITY.md)

[Album and library](files.md)
