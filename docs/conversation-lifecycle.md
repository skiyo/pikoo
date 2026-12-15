# Conversation lifecycle

**English** | [简体中文](conversation-lifecycle.zh-CN.md) · [Documentation](README.md)

**What happens after “Hi, Pikoo”?** In unmuted standby, the [wake detector](../models/hi-pikoo/README.md) listens locally. A successful trigger requests a voice session. Wait for the greeting to finish before asking a question. If the child prefers a button, use K2 on [Audio Board](audio-board.md) or BOOT on [DualEye](dualeye.md).

The [session plugin](../firmware/plugins/interaction/) coordinates voice actions with the board preset. Audio processing runs independently of backend HTTP. [ESP32-S3 Core](local-agent.md) has USB memory and optional network text tasks.

## Audio Board voice session

```mermaid
stateDiagram-v2
    [*] --> Standby
    [*] --> Connecting : Eligible cold start
    Standby --> Connecting : K2 or local wake
    Connecting --> Cue : Live ready
    Cue --> Greeting : Cue finished
    Connecting --> Offline : Connection failure
    Cue --> Offline : Audio failure
    Greeting --> Offline : Failure or timeout
    Offline --> Cooldown : Mic closed and failure feedback
    Cooldown --> Standby : Suppress local cue echo
    Greeting --> Drain : First voiced audio
    Drain --> Chat : Playback drained
    Drain --> Offline : Playback error or timeout
    Chat --> Chat : Interrupt current reply
    Chat --> Chat : Capture or review during voice
    Standby --> Preparing : Confirm standalone vision
    Preparing --> Chat : Answer playback drained
    Preparing --> Standby : Cancel or fail
    Chat --> Farewell : Camera closed and idle
    Farewell --> Cooldown : Playback drained or timeout
    Chat --> Standby : Hold K2 or disconnect
    Chat --> Muted : Mute
    Muted --> Standby : USB unmute
```

### Three ways to enter voice

| Entry | What you hear | When real mic audio begins |
|---|---|---|
| Eligible power-on, K2 or “Hi, Pikoo” from ordinary standby | Ringback, connection cue, then a greeting | Normally after the greeting drains. K2 can interrupt a greeting already playing. |
| K1 from standby, then confirm analysis | Only the answer if voice is configured and succeeds | Automatically after answer playback drains. K2 during preparation explicitly requests conversation. |
| Confirm a [library reading](files.md) | Text from the selected work | The microphone stays closed for the reading. |

Taking a photo **during** a call keeps the existing stream and does not repeat the greeting. When using K1 alone, the microphone stays off and the local wake detector pauses. Press K2 to start voice. [Follow the two photo paths](parallel-vision.md).

### Which clock is running?

| Phase | Budget and next step |
|---|---|
| Ordinary dial | 20 s through a valid `session.started`, including Wi-Fi, clock, proxy, TLS and WebSocket upgrade. The upgrade does not restart the timer. |
| Connection cue | 3 s of its own. The cue means the session started. The greeting can still fail. |
| Live greeting | Allow 10 s to receive voiced audio, then 10 s from that first audio for playback and drain. Failure keeps the mic closed. |
| Chat | With the camera closed, allow 20 s without effective activity after speech and tasks settle. A pending transcript may get another 3 s. |
| Camera open | Pause the idle farewell through preview, capture, review, analysis and answer. Closing starts a new 20 s interval. A provider limit can still end the call. [Photo timeouts](camera.md#controls-and-time-limits) run separately. |
| Farewell | Stop real mic upload. Ask Live once to say goodbye on the current connection. Close after playback drains or after 10 s, whichever comes first. |
| Return to standby | Suppress local prompt echo and allow a 500 ms guard. A power cut cannot play a farewell. |

DualEye uses `companion` and a 60-second idle timeout. Explicit End clears recent context. Ordinary idle standby keeps it in RAM for up to five minutes.

### When the room goes quiet

For example, if the last reply ends at 12:00:00 and no new input or work arrives, the Audio Board requests a goodbye around 12:00:20. The 20 seconds cover inactivity, so a long reply can play to completion. Live uses the configured voice and language. When local wake is enabled and ready, the farewell can sound like “I'll rest now. Just say ‘Hi, Pikoo’ when you need me.” Otherwise it skips the wake reminder. A short K2 press during the goodbye resumes the conversation. A deliberate hangup or mute stops voice directly.

Pikoo uses a WebSocket. OpenAI charges GPT-Live voice time [by the second](https://developers.openai.com/api/docs/guides/voice-latency-cost?api=live), including quiet time and the farewell. Holding K2 ends the voice session even with the camera open. A confirmed image request can still complete independently.

## State guide

Read `interaction` together with `photo_stage`, `live_open` and `uploading` on Audio Board. The same voice state can correspond to several screens.

| Voice state | What remains possible |
|---|---|
| `standby` | In ordinary standby Wi-Fi, screen and ring turn off. An open camera can still display a preview or review. An already confirmed image request can keep Wi-Fi active after hangup. |
| `connecting`, `connected`, `greeting` | An ordinary call starts with the microphone closed. Generated silence drives the greeting. |
| `preparing` | The photo-only Live session waits for a result or playback. No real microphone upload on the automatic path. |
| `chat` | Listen, speak, interrupt and use the camera. Check the red mic indicator and `uploaded_samples`. |
| `reading`, `farewell` | The microphone stays closed. |
| Muted (`muted=true`) | Stop capture, uploads and local wake. This flag is independent of the screen. USB `unmute` restores eligibility. |

Stopping speech leaves the call open. Holding K2 ends voice while preserving the camera. Stopping image analysis invalidates its own request. A committed file or data change survives cancellation. A request for `display_power` off can return `busy` while the camera is open. [DualEye controls](dualeye.md) · [Audio Board controls](audio-board.md)

## Reconnection and errors

See [cold-start protection and the first disconnect reason](stability.md). Audio Board closes voice on disconnect or when the current stage times out. It briefly shows the failure and enters local standby. An already confirmed vision request can continue if Wi-Fi is still available. A new call requires an explicit start after hangup.

On DualEye, a recoverable disconnect can re-establish the configured session; old playback must not resume. Permanent credential/configuration errors require configuration repair. A brief successful connection is not proof of uninterrupted playback. Use redacted status counters for repeated failures and test both cancellation-before-write and disconnect-after-write separately.

[Controls](usage.md) · [Architecture](architecture.md) · [Troubleshooting](troubleshooting.md)
