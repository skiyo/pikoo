# Conversation lifecycle

**English** | [简体中文](conversation-lifecycle.zh-CN.md)

All profiles share the Agent. Core supports offline memory and configured text reasoning over USB. The voice interaction preset governs connection, microphone and standby timing. Audio processing runs independently of backend HTTP.

Audio Board `camera_companion` has three entry points:

| Entry | Sequence |
|---|---|
| Cold power-on on battery | Ring while connecting. Play the connection cue when Live is ready. Open the microphone only after the Live greeting drains |
| Press K2 or say “Hi, Pikoo” in standby | Ringback, connection cue and Live greeting with the camera closed |
| Hold K1 in standby | Start local preview with the microphone off. Press K2 to add voice |

Hold K1 during chat to preview while continuing to talk. Press K1 to stop capture and Live before shooting. Press K1 again at least 600 ms after review is visible to confirm. Hold K1 to return to preview. Press K2 to cancel review or analysis. Hold K2 to stop all interaction and enter standby with a soft end cue.

Send uses the configured image-capable `llm` Responses endpoint once per confirmation. A short K1 press during a request cancels it. A service or network failure returns to the same local review with an error and a fresh confirmation is required. The screen displays the returned short answer first. A new Live connection receives the answer as text for playback, then opens the microphone for follow-up once playback drains. Cancel or timeout restores the previous standby or chat state. [Camera controls](usage.md#camera)

Audio Board retires after 30 seconds without effective interaction, once the active utterance, playback or task settles. It stops capture, requests a Live farewell and disconnects after playback. Greeting and farewell each have a 10-second timeout. Only generated silence is sent as audio during these intervals, which still count as session time. There is no prerecorded speech on failure or timeout. Cutting power cannot trigger a farewell. In standby it turns off Wi-Fi, the display and the ring, keeping wake audio local. DualEye uses `companion` and a 60-second idle timeout. Explicit End clears recent context; ordinary standby retains bounded context.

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

Session state is separate from decorative actions: a smile sets only a temporary eye expression; stop-speaking cancels the reply while remaining available; sleep ends the session, returns to standby and closes the eyes on DualEye; microphone-off disables capture until restored by button or USB. Zero backlight brightness changes neither microphone nor session state and can be restored by voice or USB. Session end/reconnect clears temporary actions while retaining gain and brightness preferences.

## Reconnection and errors

Audio Board closes voice on disconnect or if the connection does not become ready within 15 seconds. It briefly shows the failure and enters local standby. The next wake makes a fresh connection attempt.

On DualEye, a recoverable disconnect can re-establish the configured session; old playback must not resume. Permanent credential/configuration errors require configuration repair. A brief successful connection is not proof of uninterrupted playback. Use redacted status counters for repeated failures and test both cancellation-before-write and disconnect-after-write separately.

[Controls](usage.md) · [Architecture](architecture.md) · [Troubleshooting](troubleshooting.md)
