# Conversation lifecycle

**English** | [简体中文](conversation-lifecycle.zh-CN.md)

All profiles share the Agent. Core supports offline memory and configured text reasoning over USB. The voice interaction preset governs connection, microphone and standby timing. Audio processing runs independently of backend HTTP.

Audio Board `camera_companion` has three entry points:

| Entry | Sequence |
|---|---|
| Cold power-on on battery | Play the local greeting while Wi-Fi can connect. The microphone starts after the greeting and Live readiness |
| “Hi, Pikoo” in standby | Play the local acknowledgment and open the microphone once Live is ready |
| Short K2 press in standby | Wake the display, start Wi-Fi in parallel and capture a local still. Keep the microphone off through review |

During chat the active rear display shows local 4:3 preview. Short K2 pauses the reply, stops microphone upload and closes Live before shooting. The local review lasts up to 30 seconds. Short K2 retakes and a one-second hold confirms Send. Touch also provides Cancel. If camera or display initialization fails, K2 briefly shows `CAMERA NOT READY` and flashes amber twice. In standby this falls back to the ringback, success cue and greeting sequence before opening the microphone.

Send uses the configured image-capable `llm` Responses endpoint once per confirmation. A short K2 press during a request cancels it. A service or network failure returns to the same local review with an error and a fresh confirmation is required. The screen displays the returned short answer first. A new Live connection receives the answer as text for playback, then opens the microphone for follow-up once playback drains. Cancel or review timeout also resumes chat when Live is available. [Camera controls](usage.md#camera)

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
