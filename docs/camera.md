# Camera and vision · Audio Board

**English** | [简体中文](camera.zh-CN.md) · [Documentation](README.md)

> **Experimental build privacy notice** — On the Audio Board built with `--live-video`, holding K1 dials and starts the camera. Live receives video once connected. Charges may apply. Hold K3 in standby for the album. See [video controls and test limits](camera.md#live-12-transport-experiment). The regular controls below apply to the default build.

**Try an offline shot first.** From standby, hold K2 for a second. Frame a card with no personal details and tap the white circle on the right. Check the still after lifting your finger. Hold K2 to discard and close. No network or card is required.

[Hardware requirements](audio-board.md) · [Service setup](configuration.md#pick-the-services-for-a-task) · [How voice and vision cooperate](parallel-vision.md)

## From a question to an answer

Tap the white circle or K3 to take a picture. The left side shows the whole image. Touching it in preview or review has no effect. Controls highlight on contact and act on release. Slide off to cancel. After the whole still appears, wait 600 ms before acting.

**Analysis may incur vision and Live charges.** Inspect the background. Tap the green **✓** or press **K3** again to send one JPEG and the relevant question. Successful recognition also attempts to save the file on an [authorized SD card](files.md) and write an observation to SQLite when automatic memory is on. You can turn either off over [USB](usb.md) first.

Live can use the observation in RAM immediately. The photo queue holds up to 32 observations within 128 KiB, separate from the automatic activity queue. It holds no JPEGs. The device defers the Flash write until after the call. A power cut can lose a pending observation even if the card already has the original. Wait for each receipt before switching off.

| Goal | Action | Result |
|---|---|---|
| Retake or discard | Tap the curved arrow or hold K2 | No submission. Previous copies remain. |
| Ask about the photo | Tap ✓ or press K3 after review | Tap × while sending to cancel. Bytes already sent cannot be recalled. |
| Take another | Tap the camera on the result screen | Return to preview. An existing call continues. |

After confirmation, three markers advance from left to right. A blue Wi-Fi symbol with a moving light means connecting. The mint ring around the arrow fills as the device writes the request body. A gold eye with a moving light means the upload is complete and the model has yet to reply. Tap × to cancel during any of these stages.

The picture stays visible. A green check confirms a card copy. A gold star confirms a committed memory. A red exclamation mark signals a failure for that destination. Ask follow-ups after Live speaks. The red mic signals real audio upload. Standalone preparation sends synthetic silence.

```mermaid
stateDiagram-v2
    [*] --> Preview
    Preview --> Capture
    Capture --> Review
    Review --> Preview
    Review --> Review
    Review --> Sending: Tap checkmark or K3
    Sending --> Review
    Sending --> Answer
    Answer --> Preview
    Preview --> Album
    Album --> Preview
    Album --> Review
    Answer --> [*]
```

## Controls and time limits

Hold K2 to close. Preview, review and result stay open. After 30 idle seconds in review, results or the album, brightness falls to 20% of its setting. The first touch or K3 press only wakes the display. Wait 600 ms before confirming. An early, held or cross-page press, a read fault or multiple contacts cannot confirm.

Tap the album to stop capture. Open a thumbnail, swipe between photos and hold K1 to start or end a call. Live says goodbye after 20 quiet seconds. Confirmed analysis defers the timer through narration. The picture survives hangup.

A short gold bar beside a picture marks a pending observation. A star means SQLite has committed it. Reopening a shot during the call can use the draft only if the card generation, file number, seal and memory policy still match. Recheck after card changes, revocation or failure. Browsing does not upload the original again.

| Fault check | Budget |
|---|---|
| No usable preview | 6 seconds, up to 10 seconds if the sensor is already retrying |
| Still capture | 18 seconds |
| Standalone Wi-Fi and clock setup after confirmation | 20 seconds |
| Live setup and vision once the network is ready | 20 and 25 seconds respectively, potentially in parallel. Vision includes queueing. |
| Speech submission to acknowledged, voiced speaker output | 15 seconds |
| First confirmed voice to playback drain | A separate 30 seconds. Later audio cannot extend it. |

Preview targets up to 15 fps. On the 12 MHz Audio Board the OV5640 uses HQVGA timing and produces a **224 × 168 JPEG** matching the viewfinder. The ESP32-S3 decodes it straight to display-order RGB565 in PSRAM. This keeps uncompressed RGB565 off the camera bus during Live and skips software resizing. A busy call can reduce the displayed frame rate. Audio keeps priority.

During native preview the sensor paces acquisition. The camera worker on core 0 wakes a little early to wait for the next frame and releases the driver buffer before decoding. It can use one 64 KiB PSRAM scratch buffer for the compressed frame. With enough internal DMA space, an 8 KiB SRAM ring stages incoming bytes. If the ring does not fit at startup, the camera worker waits up to eight times for 40 ms each. It uses direct PSRAM DMA for stills or if space remains tight. Audio keeps its existing priorities and startup buffering.

The round board drives the JD9853 at 40 MHz with one clock of chip select setup and hold. See the [JD9853 timing table](https://files.waveshare.com/wiki/common/Jd9853_datasheet.pdf#page=160). The panel has no readback. Inspect the physical image after changing the cable or clock.

On every open or retake the driver reads back the sensor settings, discards older frames and verifies the JPEG markers, actual encoded dimensions, decode result and output size. An old 240 × 176 frame cannot overwrite the viewfinder. After one failed setup the worker retries the same preset. Two consecutive failed opens, three consecutive bad frames or a frame timeout select 320 × 240 JPEG recovery within the existing retry budget. Reopening the viewfinder starts with the fast preset again.

Both paths decode unscaled into a size-matched PSRAM buffer. The LCD samples QVGA rows directly into its DMA strips using precomputed columns. This avoids the decoder's per-frame 21 KiB internal scaling allocation while keeping audio and key handling at higher priority. A 224-pixel-wide preview strip holds up to 17 rows, so a complete update takes 10 address windows. Full-width strips hold 12 rows. Both paths reuse one 7,680-byte internal DMA buffer only after each transfer completes. During analysis of a stationary photo only the controls and progress indicator need refreshing.

Taking a photo reconfigures the sensor. Capture tries 1024 × 768 and can fall back to 640 × 480 before review. The reviewed JPEG is the file sent, up to 256 KiB. A relevant question recognized during preview or review can stay with this shot until you send it. Without one, the model is asked for a short description.

## If something goes wrong

- **Backwards text.** Hold a card marked `ABC 123 →` in front of the lens. In landscape, the white shutter should be on the right and the arrow should point right in both preview and local review. Hold K2 to discard. If only the picture is mirrored, check the [board profile](../firmware/boards/waveshare-audio-v1.1.json). The Audio Board sets `camera.hmirror` to `true` to compensate for the fitted OV5640. The driver checks the setting each time it opens the sensor. A failed write or readback reports `sensor_orientation`. Display rotation changes the whole interface. Previously saved JPEGs stay unchanged.

- Analysis works without a card. If you cannot see the photo clearly or the module cannot be verified, skip saving and sending. `not_probed` means the camera has yet to be probed. Open it and look for a real frame.
- If the screen goes dark just after confirmation, check `session trace` before restarting. A `display_late` probe can clear with `display_resumed`. A `display_stall` triggers panel recovery. A cancelled send can return to review if recovery succeeds. Allow the photo to finish redrawing and wait 600 ms before confirming again.
- A stopped or failed request requires fresh confirmation. Pikoo never automatically resends the photo. Cancellation cannot recall bytes already sent.
- Missing narration? Check [USB evidence](usb.md#camera-and-voice-diagnostics) before submitting again. The screen keeps the photo and icons. Use `extension camera off` or `extension camera default` during maintenance.

[Diagnose the display or camera](troubleshooting.md) · [Photo state machine](../firmware/plugins/interaction/photo_flow.hpp) · [Data flow](../SECURITY.md)

[Album and library](files.md)

## Live 1.2 transport experiment

**Development only.** Use a non-private test scene. Keep the regular image available for rollback. A local image on the panel does not prove that a remote model received a frame.

| Action | Experimental Audio Board |
|---|---|
| Hold K1 for one second | Dial with a local preview. Live can receive images before the greeting finishes. Real audio upload waits for the greeting to drain. Hold again to cancel or hang up. |
| Hold K2 during the call | Toggle the negotiated video uplink. Standby K2 has no action. The service may retain earlier frames in the current conversation. |
| Tap the white circle or short press K3 | Save an HD still on an authorized card. No separate HD upload or photo memory. Live may still see the surrounding preview. |
| Hold K3 in standby | Open local photos and works. Select a photo, tap the eye and review for at least 600 ms. A fresh checkmark tap or K3 submits this file for paid analysis. The star follows a memory receipt. Tap the speaker to request paid narration. |

The video path samples a visible 224 × 168 preview at a target of 1 FPS and reduces its own copy to 128 × 96 before H.264 encoding. This preserves the original local preview and HD still. The local target remains 15 FPS. Small text and fast motion may be missed. A single encoder slot prevents a backlog. It rejects captures older than 500 ms, drops encoded images at 750 ms and pauses video after three consecutive expirations. Audio pressure can pause video earlier. If either CPU reports no idle cycles for 600 ms, the camera worker yields additional time. At 3.5 seconds the device suspends video. The task watchdog remains enabled. After overload the sender may try once after five healthy seconds if it shared a frame. A manual stop cancels recovery. USB voice wake and reading do not select a video call. The proxy must permit both the API and the authenticated ICE media candidate. A successful HTTP CONNECT can still precede a route rejection. Check a completed ICE exchange. The optional esp_peer 1.5.8 adapter acknowledges contiguous SCTP fragments on the selected TCP path when native receipts are absent. An SCTP receipt cannot substitute for the application's final event. Revalidate fragmentation and peer callbacks when upgrading the library. Before starting a call, missing video configuration selects ordinary voice. Never start another paid session on an uncertain result.

Inspect `status` for `rtc_started`, `rtc_closed`, `rtc_tx`, `rtc_rx`, `rtc_max_gap_ms`, `rtc_frames`, `rtc_drop` and `rtc_encode_us`. Counts are local. A missing close receipt leaves final usage unconfirmed. Inspect `session trace` for `rtc_load` (0 normal, 1 slower preview, 2 video budget exhausted), `rtc_voice_only`, `rtc_camera_off`, `rtc_retry`, `still_saved` and `still_failed`. An upload queue overflow, display stall or unexpected share blocks release.

Only the Audio Board test profile includes this experiment. Build with `bash tools/build-device.sh --board waveshare-audio-v1.1 --live-video`. The regular firmware retains the controls and photo review above. This profile keeps the regular audio path available. It links Espressif's peer and H.264 components, and drops unused ESP-DL operators for the existing speech front end. The experimental call uses 40 ms of 8 kHz mono PCMU per audio packet to reduce CPU load. This narrows speech bandwidth. Evaluate echo and intelligibility before deployment. Check the operator requirements again before enabling a neural speech front end.

After the build, verify the video profile against its own dependency lock. Pass the build directory you used if you set `PIKOO_BUILD_DIR`. This check reads the application locally. It never opens the serial port.

```bash
python tools/wake_distribution.py --board waveshare-audio-v1.1 --live-video --build firmware/build-audio-live-video
```

Mute the board over USB and leave it in standby with the camera closed. Use a serial terminal. A physical key, `mute` or `end` requests cancellation. Connection timeouts still apply. None of the tests reads the camera, microphone, album or conversation history.

| USB command | Scope | Evidence |
|---|---|---|
| `video check` | Local loopback only. Wi-Fi stays off. | Two peers exchange synthetic PCMU packets and 4 KiB ordered messages. A software decoder checks eight bars after H.264 transport, including a stop and resume. Compare TX, RX and timestamps. The first RTP packet may be lost during startup. |
| `video route` | Uses the configured HTTPS proxy and API key to request a [Live preconnection](https://developers.openai.com/api/docs/guides/voice-webrtc?api=live). | Checks SDP and a TCP tunnel without applying the answer. HTTP 201 and CONNECT 200 alone establish no media delivery. |
| `video link` | **May incur Live charges.** Activates one synthetic connection using the existing proxy after the loopback check. | Looks for an opened data channel, `session.started`, a control receipt, decodable sound, a description of the synthetic picture and `session.closed`. |

The diagnostic uses the official endpoint, `gpt-live-1.2`, `marin` and `store=false`. External UDP is blocked for the peer. The TCP transport accepts only one public passive candidate from the authenticated answer over the existing HTTPS proxy. No direct fallback or automatic redial is available in the experiment. Never publish session tickets, SDP, transcripts or network credentials. Check standby, radio shutdown and zero microphone uploads after the test.
