# Conversation lifecycle

**English** | [简体中文](conversation-lifecycle.zh-CN.md)

All profiles share the Agent. Core supports offline memory and configured text reasoning over USB. The voice interaction preset governs connection, microphone and standby timing. Audio processing runs independently of backend HTTP.

Audio Board `camera_companion` has three entry points:

| Entry | Sequence |
|---|---|
| Cold power-on on battery | Play the local greeting while Wi-Fi can connect. The microphone starts after the greeting and Live readiness |
| “Hi, Pikoo” in standby | Play the local acknowledgment and open the microphone once Live is ready |
| Short K2 press in standby | Wake, briefly show `CAMERA NOT READY` and flash amber twice. Ringback repeats one second on and four seconds off during connection. Once connected, the success cue and greeting finish before the microphone opens |

An active K2 press displays the camera-unavailable feedback. Shipped firmware reports the camera as `absent`. The OV5640 fixture verifies registration and readiness. Physical preview, capture, confirmation, upload and image recognition are planned.

Audio Board retires after 30 seconds without effective interaction, once the active utterance, playback or task settles. It stops cloud capture and closes Live before playing the local farewell. In standby it turns off Wi-Fi, the display and the ring, keeping wake audio local. DualEye uses `companion` and a 60-second idle timeout. Explicit End clears recent context; ordinary standby retains bounded context.

## State guide

| State | Audio/network behavior | User action |
|---|---|---|
| Unconfigured | No voice session | Provision over USB |
| Idle | Local wake audio stays on the device. Audio Board turns off Wi-Fi, display and ring | Say “Hi, Pikoo”. DualEye also supports BOOT. Audio Board K2 wakes the shutter flow |
| Connecting / greeting | TLS, session setup and local cues. Audio Board upload stays at zero | Wait for the complete cue, or inspect failure status |
| Active | Capture/upload and playback follow session events | Ask, follow up, interrupt |
| Farewell | Backend cancelled; goodbye drains | Wait, or address a new question |
| Muted | Capture/upload disabled; queue cleared | Hold BOOT on DualEye or send USB `unmute` |

Cancellation has two parts: invalidate backend result tokens and change playback generation. This prevents an old network response or queued audio from reappearing in a new turn. It does not undo a mutation already committed before cancellation.

Session state is separate from decorative actions: a smile sets only a temporary eye expression; stop-speaking cancels the reply while remaining available; sleep ends the session, returns to standby and closes the eyes on DualEye; microphone-off disables capture until restored by button or USB. Zero backlight brightness changes neither microphone nor session state and can be restored by voice or USB. Session end/reconnect clears temporary actions while retaining gain and brightness preferences.

## Reconnection and errors

Audio Board closes voice on disconnect or if the connection does not become ready within 15 seconds. It briefly shows the failure and enters local standby. The next wake makes a fresh connection attempt.

On DualEye, a recoverable disconnect can re-establish the configured session; old playback must not resume. Permanent credential/configuration errors require configuration repair. A brief successful connection is not proof of uninterrupted playback. Use redacted status counters for repeated failures and test both cancellation-before-write and disconnect-after-write separately.

[Controls](usage.md) · [Architecture](architecture.md) · [Troubleshooting](troubleshooting.md)
