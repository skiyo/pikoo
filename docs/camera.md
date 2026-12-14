# Camera and vision · Audio Board

**English** | [简体中文](camera.zh-CN.md) · [Documentation](README.md)

**Practice discarding a photo first.** Choose a card with one word and no personal details. From standby, hold K1 until the preview moves. Press K1 to capture, review the whole picture together and press K2 to discard. The viewfinder stays local. [Hardware requirements](audio-board.md)

For voice questions, set up Live and a [vision-capable Responses endpoint](configuration.md#pick-the-services-for-a-task). The [camera Skill](../firmware/plugins/camera/SKILL.md) guides preview and capture. The on-device review controls decide whether a picture leaves the board.

## From a question to an answer

1. During chat say “open the camera” to preview, or “read this page” to request capture. A voice shutter waits for a visible, stable frame. Capture ends the original Live session and closes the microphone.
2. Inspect the exact image. After the image has been fully visible for 600 ms, press K1 again or tap the green check. **Voice, model calls and USB cannot confirm upload.**
3. Check the on-screen answer. With Live configured, a new voice session can read the answer and listen for a follow-up. The image goes to the configured image model, the answer text goes to Live.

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
    Sending --> Review : Failure or timeout
    Sending --> Answer : Vision result
    Review --> Idle : Cancel or expire
    Preview --> Idle : Close or expire
    Answer --> Idle : Close camera
```

## Controls and time limits

Hold for one second. A short press acts on release. Chat starts with the camera closed.

| State | Press K1 | Hold K1 | Press K2 |
|---|---|---|---|
| Standby or chat | Open library in standby with SD enabled, otherwise show camera hint | Open preview | Wake, cancel connection, interrupt playback or refresh the listening timer |
| Preview | Capture after the first displayed frame | Close preview | Add voice to standalone preview |
| Review | Confirm send | Return to preview | Cancel |
| Analyzing | Cancel | Close camera | Cancel |
| Answer | Return to preview | Close camera and keep chat | Interrupt and listen |

The top right of the 1.47-inch landscape display shows the agent name, network and USB data connection. A centered waveform follows the audio level while listening or speaking. The viewfinder and review keep the picture on the left and the controls in the rightmost 92 pixels. Touching the picture does nothing. Answers appear below the status area.

Tap the white shutter on the right to capture or the cross to close. During review, tap the cross to cancel, the arrow to retake, save to keep a local copy, or the green check to send. The clock below the check shows seconds remaining. Wait 600 ms after the photo is fully drawn before a new K1 press. A chord cannot send. Hold K2 to exit anywhere. Preview and review each expire after 30 seconds. Cancel returns to standby for standalone photos or resumes the previous chat. Analysis times out after 25 seconds. A failed send retains the image for fresh confirmation.

Preview targets up to 15 fps at 320 × 240. The display refreshes just the picture while the controls stay unchanged. Actual speed depends on exposure, decoding and panel transfers. Capture tries 1024 × 768 first and can fall back to 640 × 480 before review. The reviewed JPEG is the exact file sent and it is limited to 256 KiB. Unsaved photos stay in RAM. Analysis works without a card. The firmware uses a recent question about the image if one was recognized before capture. Otherwise it asks the model for a short description. Wi-Fi and an image-capable Responses model in `llm` are needed for Send.

The device probes the camera on first capture or preview. Use USB `status` to inspect `photo_stage`, `camera_error`, and capture and confirmation counters. During steady preview, divide the change in `camera_display_frames` by the elapsed seconds for the LCD update rate. Compare with `camera_preview_frames` (decoded), `camera_decode_us` (last decode in microseconds) and `camera_preview_latency_ms` (decode completion to display transfer completion in milliseconds). Use `extension camera off` to disable the built-in camera. `default` restores the configured startup choice. [Lifecycle](conversation-lifecycle.md)

## If something goes wrong

`not_probed` means the device can attempt to open the camera. Confirm a visible frame before calling preview successful. The shutter ends the original tool task, so the review image is the capture receipt. A failed send requires another physical confirmation. Cancel stops further processing but cannot recall bytes already transmitted.

[Diagnose the display or camera](troubleshooting.md) · [Photo state machine](../firmware/plugins/interaction/photo_flow.hpp) · [Data flow](../SECURITY.md)

[Album and library](files.md)
