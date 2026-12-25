# Conversation lifecycle

**English** | [简体中文](conversation-lifecycle.zh-CN.md) · [Documentation](README.md)

[Audio Board controls](audio-board.md) · [Transport](parallel-vision.md) · [DualEye](dualeye.md)

## Audio Board voice session

Holding K3 for one second starts a potentially billable call. The default video profile may share the view after connection. Hold K3 again to stop, even during dialling or goodbye. A new press is required for another call.

```mermaid
stateDiagram-v2
  [*] --> Standby
  Standby --> Connecting: K3
  Connecting --> Connected: Live ready
  Connected --> Chat: Cue done and mic ready
  Chat --> Chat: K2 lens toggle
  Chat --> Farewell: 20 s quiet
  Chat --> Standby: K3
  Connecting --> Standby: K3
  Connecting --> Offline: Timeout
  Connected --> Offline: Cue or mic error
  Offline --> Standby
  Farewell --> Standby: Drained or timeout
```

### Which clock is running?

| Start | Limit | Result |
| --- | --- | --- |
| Dial | 20 s | Wi-Fi, clock and connection share one budget. No second dial on failure. |
| Live ready | 3 s | Play the local connected tone. A failed cue or capture leaves the mic closed. |
| Mic ready | About 1.5 s | Ask the configured Live voice for a single short hello only if the child has stayed silent. |
| Farewell | 10 s | Release after playback drains or on timeout. |

### When the room goes quiet

After speech and work finish, count 20 quiet seconds. With no exchange, count from mic activation. Video, silence packets and the opening reminder do not count as a new turn. Pending transcript classification can add a short grace period. At timeout stop the lens and mic, then request a brief goodbye mentioning the third button.

## State guide

A brief sound in the echo-cancelled input postpones the request for 260 ms. Sustained speech (120 ms), user text, a task or a reply can suppress it. The offer expires three seconds after the mic opens. The sender checks again before dispatch.

On a K3 WebRTC call, speaking before the hello request takes the normal direct path. Once the sender issues the request it keeps a 200 ms lead-in in PSRAM. If a child interrupts, Pikoo silences the unplayed hello and asks Live to yield. The sender waits up to 3.2 seconds for the first audible hello packet. If one arrives in time, the overlap protection runs for 1.6 seconds from that packet. The buffer holds up to 76 packets of 40 ms each. A full buffer starts draining immediately, limiting the added backlog to 3 seconds.

This can delay the first answer. Audio continues at its normal cadence, using silence while waiting. The sender catches up during sustained quiet, preserves speech marked by the audio front end, and discards pending audio on hangup or a change of microphone stream. Nothing is replayed, saved to disk or sent to an additional service. Test recognition separately from local audio delivery.

On each new microphone stream the audio front end first processes four pairs of silent input blocks (mic and reference). The first captured frame stays intact. The processing task removes only the matching synthetic sample count before voice detection or transmission. Check this by hanging up mid-word, reconnecting in silence, then speaking immediately on a fresh connection.

## Reconnection and errors

Check [the trace](stability.md). A missing optional hello is compatible with a healthy call. A transport loss ends this session. A library reading needs a separate selection and short K1 confirmation and uses no microphone. Wake testing stays local. The other boards keep their own policies.
