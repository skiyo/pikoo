# How a photo joins a conversation

**English** · [简体中文](parallel-vision.zh-CN.md) · [Documentation](README.md) · [Camera controls](camera.md)

The Audio Board can keep a picture on screen after a call ends. It can also keep a call open after the picture is gone. **K1 controls the picture. K2 controls voice.** A separate action on the review screen authorizes sending one JPEG. The sensor never streams video to Live.

> **Development firmware.** The controller tests use simulated time, transport and audio. Verify the mic indicator, speech timing, provider behavior and memory headroom [on a board](stability.md#camera-and-voice-on-the-same-board).

## During a call

Point the camera at a leaf. Ask “What kind of tree is this?” Take a picture and check the background. After you confirm, ask why leaves change color. Pikoo can answer the second question while the first photo is being analyzed.

```mermaid
sequenceDiagram
    participant U as Family
    participant P as Pikoo
    participant V as Vision
    participant L as Live
    U->>P: Capture and review locally
    U->>P: Confirm this picture
    par One vision request
        P->>V: JPEG and relevant question
        V-->>P: Observation for the screen
    and Existing call
        U->>P: Ask another question
        P->>L: Ongoing microphone audio
        L-->>P: Spoken reply
    end
    P->>P: Wait for a conversational pause
    P->>L: Offer quoted text once
    L-->>P: Receipt, then audio if generated
```

The local Agent checks for recent speech, pending replies, prompts and other work before speaking up. It can show text while waiting. There is no second greeting. **The microphone stays live.** Hold K2 to end the call. An analysis you already confirmed can finish on screen without redialing.

## From standby

Holding K1 opens the camera locally. It suppresses local wake detection during standalone use. K2 can start an ordinary call at any time while unmuted. The following path assumes you leave K2 alone.

```mermaid
sequenceDiagram
    participant U as Family
    participant P as Pikoo
    participant V as Vision
    participant L as Live
    U->>P: Preview, take a photo, review
    U->>P: Confirm analysis
    P->>P: Acquire Wi-Fi and sync time
    par Independent vision request
        P->>V: One reviewed JPEG
        V-->>P: Text for the screen
    and Optional voice setup
        P->>L: Connect without a greeting
        L-->>P: Session ready
        P->>L: Generated silence
    end
    P->>L: Offer the observation once
    L-->>P: Matching receipt and spoken audio
    P->>P: Finish playback and drain
    P->>L: Start real microphone audio
```

The two online operations may both incur charges. If vision finishes first, the screen can show the result immediately. If Live finishes first, it waits with synthetic silence. **A text receipt never opens the microphone.** The automatic path requires voiced output written to the speaker and a drained playback queue. Pressing K2 during preparation explicitly switches to conversation and can open the mic earlier.

| Event | Camera and vision | Voice |
|---|---|---|
| Vision fails or you stop analysis | Return to review while the display works. A retry needs fresh consent. | Release a photo-only connection. Keep a user-started call. |
| Live fails while Wi-Fi works | Allow the confirmed request to finish and show text. | No automatic redial. |
| K2 held before a result arrives | Keep the picture and any pending request. | Remain disconnected. Start voice explicitly to allow a pending answer to be spoken. |
| K2 or USB `wake` starts a new call on the same answer after narration was offered | Keep the text until close or retake. Never resubmit the image. | On entering chat, queue the quoted text once via `session.thinking.append` for follow-ups without requesting a replay. |
| Wi-Fi lost | Local preview still works. An unfinished send returns to review. | A connected call can end. |
| Close the camera or retake | Discard the superseded result. Previously saved files remain. | A normal call continues. Closing restarts its 20-second idle timer. |

## Where work crosses a boundary

| Owner | Responsibility and evidence |
|---|---|
| [Camera and display](../firmware/platform/esp32/main/visual_workers.inc) | Render local frames. The displayed photo ID, visible panel, completed transfer and a fresh gesture after 600 ms are required for consent. |
| [Session task](../firmware/platform/esp32/main/photo_controller.inc) | Hold the relevant visual question through composition. Recheck the module and match `camera_session`, `photo_id` and `request_id` before accepting a result. |
| [Vision worker](../firmware/platform/esp32/main/vision_worker.inc) | Stream one immutable JPEG through its own HTTPS client. Share the configured `llm` endpoint with ordinary reasoning. Keep cancellation and deadlines separate. |
| [Ordinary reasoning](../firmware/platform/esp32/main/backend_worker.inc) | Handle delegated work and search. Postpone automatic memory summaries during vision. [Resource limits](architecture.md#concurrent-vision-on-audio-board) can serialize HTTP requests. |
| [Live Agent](../firmware/core/pikoo_agent.cpp) | Submit bounded, quoted text through `session.commentary.append`. Check `session.commentary.appended` against the outgoing event ID. A camera tool receipt alone cannot authorize this request. |
| [Playback](../firmware/platform/esp32/main/audio_pipeline.inc) | Track the audio generation and the first voiced write. A continuous stream cannot identify the exact words the family heard. |

The reviewed JPEG is released after successful analysis unless a separately authorized file operation still holds it. A follow-up can use the temporary observation. For unseen detail, take another photo. Cancellation cannot recall bytes already sent. See [privacy](../SECURITY.md), [USB evidence](usb.md#camera-and-voice-diagnostics) and [fault isolation](troubleshooting.md#photo-or-voice).
