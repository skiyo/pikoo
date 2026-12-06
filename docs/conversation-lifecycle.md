# Conversation lifecycle

**English** | [简体中文](conversation-lifecycle.zh-CN.md)

All profiles share Agent sessions. DualEye uses local wake in standby. Audio Board keeps capture off in standby and starts it after the K2-initiated Live session is ready. Core uses USB for local memory and configured text reasoning. Voice capture and playback run independently of backend HTTP.

Voice moves from idle through connecting and active back to idle. Interruption cancels work and queued playback. The complete transcript determines whether to stop. Explicit End clears recent context. An ordinary 60-second idle timeout keeps bounded context. Farewell cancels backend work and drains goodbye audio. A clearly addressed new question can resume the interaction.

## State guide

| State | Audio/network behavior | User action |
|---|---|---|
| Unconfigured | No voice session | Provision over USB |
| Idle | DualEye local wake or Audio Board capture off | DualEye wake phrase or BOOT. Audio Board K2 hold |
| Connecting | TLS/session setup; wait for readiness | Wait for greeting or inspect a failure |
| Active | Capture/upload and playback follow session events | Ask, follow up, interrupt |
| Farewell | Backend cancelled; goodbye drains | Wait, or address a new question |
| Muted | Capture/upload disabled; queue cleared | Hold BOOT on DualEye or send USB `unmute` |

Cancellation has two parts: invalidate backend result tokens and change playback generation. This prevents an old network response or queued audio from reappearing in a new turn. It does not undo a mutation already committed before cancellation.

Session state is separate from decorative actions: a smile sets only a temporary eye expression; stop-speaking cancels the reply while remaining available; sleep ends the session, returns to standby and closes the eyes on DualEye; microphone-off disables capture until restored by button or USB. Zero backlight brightness changes neither microphone nor session state and can be restored by voice or USB. Session end/reconnect clears temporary actions while retaining gain and brightness preferences.

## Reconnection and errors

Audio Board stops voice on disconnect. After Wi-Fi and time are ready, hold K2 to start a new session.

On DualEye, a recoverable disconnect can re-establish the configured session; old playback must not resume. Permanent credential/configuration errors require configuration repair. A brief successful connection is not proof of uninterrupted playback. Use redacted status counters for repeated failures and test both cancellation-before-write and disconnect-after-write separately.

[Controls](usage.md) · [Architecture](architecture.md) · [Troubleshooting](troubleshooting.md)
