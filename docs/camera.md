# Camera and vision · Audio Board

**English** | [简体中文](camera.zh-CN.md) · [Documentation](README.md)

**Try a local photo first.** Start in ordinary standby after any startup call ends. Hold K1 for about one second and wait for a moving picture. Aim at a card without personal details. Press K1 briefly to take a photo. Inspect the whole frame and tap × to discard it. This exercise needs no Wi-Fi, Live or SD card.

[Hardware requirements](audio-board.md) · [Service setup](configuration.md#pick-the-services-for-a-task) · [How voice and vision cooperate](parallel-vision.md)

## From a question to an answer

1. **Frame the picture.** Use K1 to open the camera. During chat, say “Open the camera” for a preview or “Read this page” for capture. A voice shutter waits for a stable frame. The shutter gives visual feedback. The photo stays on the board.
2. **Review it together.** Check the whole picture, especially the background. Wait 600 ms after the image finishes drawing. Release the keys and screen before making a choice below. Voice, model calls and USB cannot confirm for you.
3. **Decide whether to go online.** Analysis sends one JPEG and the related question to the vision service. Live gets the observation text. Both services may charge. You can ask follow-ups after analysis. Save first if you want the original picture.

| Goal | On the review screen | What happens |
|---|---|---|
| Discard | Tap × | Close the camera. A current call and earlier saved copies survive. |
| Retake | Tap the curved arrow or hold K1 | Return to preview without sending this shot. |
| Keep it locally | Tap Save | Requires an [authorized card](files.md). Wait for `SAVED`. The picture stays in review. Saving never submits it for analysis. |
| Ask about the photo | Tap the green check or press K1 again | Authorize one online request. No automatic card write. |

**How you started determines when the mic opens.** During a call, the red microphone icon means real mic audio is still being uploaded. Keep asking other questions while you wait. Confirming from standalone review can open Live in parallel, without ringback, connection cue or greeting. The automatic path waits for the answer to play and drain before opening the mic. Press K2 to take over voice earlier, or hold K2 to hang up and leave an outstanding result on screen only.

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

A short press acts on release. Hold for about one second. Pressing both keys together cannot send. On the 1.47-inch landscape screen the picture is on the left and the controls occupy the rightmost 92 pixels. Touching the picture cannot confirm. See the [Audio Board controls](audio-board.md#buttons-change-with-the-screen) for file browsing and reading.

| Screen | Press K1 | Hold K1 | Tap × |
|---|---|---|---|
| Standby or chat | Open files in standby when available, otherwise show a hint | Open preview | Unavailable |
| Preview | Capture after the first frame, or tap the white shutter | Close camera | Close camera |
| Review | Confirm sending after the guard | Return to preview | Discard and close |
| Analyzing | Stop and return to review | Stop and close camera | Stop and return to review |
| Answer | Continue in preview | Close camera | Use K1 |

**Preview, review and answers have no viewing timer.** Close the camera manually when finished. The 20-second idle farewell pauses while the camera is open. A Live call can keep incurring charges. Closing the camera restarts the timer. Provider limits and network failures can still end a call. Hold K2 to stop voice alone. Use K1 or × to stop analysis.

| Fault check | Budget |
|---|---|
| No usable preview | 6 seconds |
| Still capture | 18 seconds |
| Standalone Wi-Fi and clock setup after confirmation | 20 seconds |
| Live setup and vision once the network is ready | 20 and 25 seconds respectively, potentially in parallel. Vision includes queueing. |
| Speech submission to acknowledged, voiced speaker output | 15 seconds |
| First confirmed voice to playback drain | A separate 30 seconds. Later audio cannot extend it. |

Preview targets up to 15 fps at 320 × 240. Capture tries 1024 × 768 and can fall back to 640 × 480 before review. The reviewed JPEG is the file sent, up to 256 KiB. A relevant question recognized during preview or review can stay with this shot until you send it. Without one, the model is asked for a short description.

## If something goes wrong

- **Backwards text.** Hold a card marked `ABC 123 →` in front of the lens. In landscape, the shutter should be on the right and the arrow should point right in both preview and local review. Tap × to discard. If only the picture is mirrored, check the [board profile](../firmware/boards/waveshare-audio-v1.1.json). The Audio Board sets `camera.hmirror` to `true` to compensate for the fitted OV5640. The driver checks the setting each time it opens the sensor. A failed write or readback reports `sensor_orientation`. Display rotation changes the whole interface. Previously saved JPEGs stay unchanged.

- Analysis works without a card. If you cannot see the photo clearly or the module cannot be verified, skip saving and sending. `not_probed` means the camera has yet to be probed. Open it and look for a real frame.
- A stopped or failed request requires fresh confirmation. Pikoo never automatically resends the photo. Cancellation cannot recall bytes already sent.
- For text without sound, check [voice and vision diagnostics](usb.md#camera-and-voice-diagnostics) before uploading again. Even if Live fails, you can read the screen. During USB maintenance, `extension camera off` disables the compiled camera and `extension camera default` restores the startup setting.

[Diagnose the display or camera](troubleshooting.md) · [Photo state machine](../firmware/plugins/interaction/photo_flow.hpp) · [Data flow](../SECURITY.md)

[Album and library](files.md)
