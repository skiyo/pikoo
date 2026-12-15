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
    Chat --> Farewell : Inactivity
    Farewell --> Cooldown : Playback drained or timeout
    Chat --> Standby : Hold K2 or disconnect
    Chat --> Muted : Mute
    Muted --> Standby : USB unmute
```

Audio Board `camera_companion` has these common entry points.

| Entry | Sequence |
|---|---|
| Cold power-on on battery | Ring while connecting. Play the connection cue when Live is ready. Open the microphone only after the Live greeting drains |
| Press K2 or say “Hi, Pikoo” in standby | Ringback, connection cue and Live greeting with the camera closed |
| Hold K1 in standby | Start local preview with the microphone off. Press K2 to add voice |

The cue means Live has started. The 20-second deadline runs from dial through a valid `session.started`. It includes Wi-Fi, clock sync, proxy negotiation, TLS and the WebSocket upgrade. The upgrade does not restart the clock. The cue and greeting use separate timers. On greeting failure the mic stays closed until a fresh wake and successful greeting. Exit guards wake detection for 500 ms and suppresses local cues. A separately confirmed [library reading](files.md) starts a `file_read` connection with the mic closed.

[Camera use](camera.md) pauses the 45-second idle farewell. The timer restarts on close. An active call continues streaming through the shutter and review. K2 ends voice on a long press and leaves the camera open. A pending answer can still appear on screen. A fresh physical confirmation is required to transmit each JPEG. From standalone preview this also allows Live setup alongside analysis, with silence until answer playback drains.

Audio Board starts its farewell after 45 seconds without effective interaction in chat, once the active utterance, playback or task settles. It stops capture, requests a Live farewell and disconnects after playback. The connection cue has its own 3-second deadline. Allow 10 seconds for the first voiced greeting audio, then 10 seconds from that first audio for playback and drain. Farewell has a 10-second deadline. A pending transcript gets up to 3 extra seconds to settle before farewell. Setup, greeting and farewell can bring a silent session past one minute. Only generated silence is sent as audio during these intervals, which still count as session time. There is no prerecorded speech on failure or timeout. Cutting power cannot trigger a farewell. In standby it turns off Wi-Fi, the display and the ring, keeping wake audio local. DualEye uses `companion` and a 60-second idle timeout. Explicit End clears recent context. Idle standby keeps it in RAM for up to five minutes.

## State guide

| State | Audio/network behavior | User action |
|---|---|---|
| Unconfigured | No voice session | Provision over USB |
| Idle | Wake audio stays local. Audio Board turns off Wi-Fi, display and ring | Say “Hi, Pikoo”. DualEye also supports BOOT. Press K2 to talk or hold K1 for preview on Audio Board |
| Connecting / greeting | Audio Board plays two nonverbal cues and sends only generated silence during the Live greeting | Wait for the greeting, or inspect failure status |
| Active | Capture/upload and playback follow session events | Ask, follow up, interrupt |
| Farewell | On idle timeout the Audio Board stops capture and waits for Live to say goodbye | Disconnect or timeout goes to standby |
| Muted | Capture/upload disabled; queue cleared | Hold BOOT on DualEye or send USB `unmute` |

Cancellation has two parts: invalidate backend result tokens and change playback generation. This prevents an old network response or queued audio from reappearing in a new turn. It does not undo a mutation already committed before cancellation.

Stopping speech leaves the conversation open. Sleep returns to standby. Muting stops both Live input and local wake. `display_power` changes screen visibility while chat continues. Reconnecting or ending a session clears temporary gestures and keeps saved gain and brightness. [DualEye controls](dualeye.md) · [Audio Board controls](audio-board.md)

## Reconnection and errors

See [cold-start protection and the first disconnect reason](stability.md). Audio Board closes voice on disconnect or when the current stage times out. It briefly shows the failure and enters local standby. The next wake makes a fresh connection attempt.

On DualEye, a recoverable disconnect can re-establish the configured session; old playback must not resume. Permanent credential/configuration errors require configuration repair. A brief successful connection is not proof of uninterrupted playback. Use redacted status counters for repeated failures and test both cancellation-before-write and disconnect-after-write separately.

[Controls](usage.md) · [Architecture](architecture.md) · [Troubleshooting](troubleshooting.md)
