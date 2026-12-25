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

A brief sound in the echo-cancelled input postpones the request for 260 ms. Sustained speech (120 ms), user text, a task or a reply can suppress it. The offer expires three seconds after the mic opens. The sender checks again before dispatch. When a child interrupts, skip queued opening audio and ask Live to yield. The model still owns the continuing speech stream. A late provider packet can overlap, so verify first syllables and interruptions on hardware. No local recorded greeting or extra voice profile is needed.

## Reconnection and errors

Check [the trace](stability.md). A missing optional hello is compatible with a healthy call. A transport loss ends this session. A library reading needs a separate selection and short K1 confirmation and uses no microphone. Wake testing stays local. The other boards keep their own policies.
