# Conversation lifecycle

**English** | [简体中文](conversation-lifecycle.zh-CN.md) · [Documentation](README.md)

Audio Board enters standby after every reset. Hold K1 for a second to start Live. Wait for the greeting to finish. Local “Hi, Pikoo” detection is optional and off by default. DualEye retains BOOT and local wake.

The [session plugin](../firmware/plugins/interaction/) coordinates voice actions with the board preset. Audio processing runs independently of backend HTTP. [ESP32-S3 Core](local-agent.md) has USB memory and optional network text tasks.

## Audio Board voice session

```mermaid
stateDiagram-v2
    [*] --> Standby
    Standby --> Connecting : Hold K1 or optional local wake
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
    Chat --> Farewell : 20 quiet seconds
    Farewell --> Cooldown : Playback drained or timeout
    Chat --> Standby : Hold K1 or disconnect
    Chat --> Muted : Mute
    Muted --> Standby : USB unmute
```

### Three ways to enter voice

| Entry | What you hear | When real mic audio begins |
|---|---|---|
| Hold K1 or use enabled local wake | Ringback, connection cue and greeting | After greeting drains |
| Hold K2, tap K3 to capture and confirm with ✓ or K3 after review | Direct answer on successful standalone vision | After playback drains |
| Confirm a [library reading](files.md) | Text from the selected work | The microphone stays closed for the reading. |

An existing conversation continues through capture and review. A standalone preview is local. [Compare both paths](parallel-vision.md)

### Which clock is running?

| Phase | Budget and next step |
|---|---|
| Ordinary dial | 20 s through a valid `session.started`, including Wi-Fi, clock, proxy, TLS and WebSocket upgrade. The upgrade does not restart the timer. |
| Connection cue | 3 s of its own. The cue means the session started. The greeting can still fail. |
| Live greeting | Allow 10 s to receive voiced audio, then 10 s from that first audio for playback and drain. Failure keeps the mic closed. |
| Chat | After speech and work finish, count 20 quiet seconds. Allow another 3 s for an unsettled transcript. |
| Camera | Preview, review and the result do not reset the timer. A confirmed request defers it through analysis and narration. |
| Farewell | Stop real mic upload. Ask Live once to say goodbye on the current connection. Close after playback drains or after 10 s, whichever comes first. |
| Return to standby | Suppress local prompt echo and allow a 500 ms guard. A power cut cannot play a farewell. |

DualEye uses `companion` and a 60-second idle timeout. Explicit End clears recent context. Ordinary idle standby keeps it in RAM for up to five minutes.

### When the room goes quiet

A reply ending at 12:00:00 can lead to goodbye around 12:00:20. If local wake is ready, Live can remind you to say “Hi, Pikoo”. Otherwise it suggests holding the first button. Manual hangup closes directly.

Pikoo uses a WebSocket. OpenAI charges GPT-Live voice time [by the second](https://developers.openai.com/api/docs/guides/voice-latency-cost?api=live), including quiet time and the farewell. Holding K1 ends the voice session even with the camera open. A confirmed image request can still complete independently.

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

Stopping speech leaves the call open. Holding K1 ends voice while preserving the camera. Stopping image analysis invalidates its own request. A committed file or data change survives cancellation. A request for `display_power` off can return `busy` while the camera is open. [DualEye controls](dualeye.md) · [Audio Board controls](audio-board.md)

## Reconnection and errors

See [cold-start protection and the first disconnect reason](stability.md). Audio Board closes voice on disconnect or when the current stage times out. It briefly shows the failure and enters local standby. An already confirmed vision request can continue if Wi-Fi is still available. A new call requires an explicit start after hangup.

On DualEye, a recoverable disconnect can re-establish the configured session; old playback must not resume. Permanent credential/configuration errors require configuration repair. A brief successful connection is not proof of uninterrupted playback. Use redacted status counters for repeated failures and test both cancellation-before-write and disconnect-after-write separately.

[Controls](usage.md) · [Architecture](architecture.md) · [Troubleshooting](troubleshooting.md)
