# Camera and vision · Audio Board

**English** | [简体中文](camera.zh-CN.md) · [Documentation](README.md)

**Try this offline.** From standalone standby hold K2 for a second. Point at a non-private card and tap K3 once when the preview is moving. Inspect the frame and tap × to discard. No network or card is needed.

[Hardware requirements](audio-board.md) · [Service setup](configuration.md#pick-the-services-for-a-task) · [How voice and vision cooperate](parallel-vision.md)

## From a question to an answer

1. **Frame and capture.** Hold K2 or explicitly ask for preview during a call. Only a new K3 tap can take the picture. A spoken question can guide later analysis.
2. **Review it together.** Check the whole picture, especially the background. Wait 600 ms after the image finishes drawing. Release the keys and screen before making a choice below. Voice, model calls and USB cannot confirm for you.
3. **Decide whether to go online.** Analysis sends one JPEG and the related question to the vision service. Live gets the observation text. Both services may charge. You can ask follow-ups after analysis. Save first if you want the original picture.

| Goal | On the review screen | What happens |
|---|---|---|
| Discard | Tap × | Close the camera. A current call and earlier saved copies survive. |
| Retake | Tap the curved arrow | Return to preview without sending. |
| Keep it locally | Tap Save | Requires an [authorized card](files.md). Wait for `SAVED`. The picture stays in review. Saving never submits it for analysis. |
| Ask about the photo | Tap K3 again | Confirm one online request. No automatic save. |

**During a call** the red mic indicates real audio upload. From standby, confirmation can start Live and vision in parallel. Live skips the greeting and uses synthetic silence until the result finishes playing. Holding K1 during preparation cancels voice. The result can still appear on screen.

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Preview : Hold K2 or request preview
    Preview --> Capture : Tap K3 on visible frame
    Capture --> Review : JPEG displayed
    Review --> Preview : Retake
    Review --> Saving : New local save gesture
    Saving --> Review : Check result before optional analysis
    Review --> Sending : Fresh K3 tap after 600 ms
    Sending --> Review : Stop, failure or timeout
    Sending --> Answer : Vision result
    Review --> Idle : Discard
    Preview --> Idle : Close
    Sending --> Idle : Hold K2
    Answer --> Preview : Touch continue
    Answer --> Idle : Close camera
```

## Controls and time limits

Hold K2 to close at any stage. Touch the library icon in preview to stop capture and browse files. On the answer page tap the return arrow for another picture or × to close.

**Only K3 can capture or send.** Release after capture. Wait for the complete review plus 600 ms before pressing again. The photo revision must match at press, release and execution. Early taps, a held key, a touch on the K3 label, a tool and USB cannot authorize upload. A failed send returns to review and requires a new gesture.

The preview, review and answer stay until closed. The independent 20-second voice clock continues except during a confirmed analysis and its narration. Hold K1 to hang up without losing the picture. A tap on × while sending cancels local handling. Data already transmitted cannot be recalled.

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

- **Backwards text.** Hold a card marked `ABC 123 →` in front of the lens. In landscape, the K3 label should be on the right and the arrow should point right in both preview and local review. Tap × to discard. If only the picture is mirrored, check the [board profile](../firmware/boards/waveshare-audio-v1.1.json). The Audio Board sets `camera.hmirror` to `true` to compensate for the fitted OV5640. The driver checks the setting each time it opens the sensor. A failed write or readback reports `sensor_orientation`. Display rotation changes the whole interface. Previously saved JPEGs stay unchanged.

- Analysis works without a card. If you cannot see the photo clearly or the module cannot be verified, skip saving and sending. `not_probed` means the camera has yet to be probed. Open it and look for a real frame.
- A stopped or failed request requires fresh confirmation. Pikoo never automatically resends the photo. Cancellation cannot recall bytes already sent.
- For text without sound, check [voice and vision diagnostics](usb.md#camera-and-voice-diagnostics) before uploading again. Even if Live fails, you can read the screen. During USB maintenance, `extension camera off` disables the compiled camera and `extension camera default` restores the startup setting.

[Diagnose the display or camera](troubleshooting.md) · [Photo state machine](../firmware/plugins/interaction/photo_flow.hpp) · [Data flow](../SECURITY.md)

[Album and library](files.md)
