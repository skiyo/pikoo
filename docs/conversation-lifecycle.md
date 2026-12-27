# Conversation lifecycle

**English** | [简体中文](conversation-lifecycle.zh-CN.md) · [Documentation](README.md)

[Audio Board controls](audio-board.md) · [Transport](parallel-vision.md) · [DualEye](dualeye.md)

## Audio Board voice session

Holding K1 for one second starts a potentially billable call. The default video profile may share the view after connection. Hold K1 again to stop, even during dialling or goodbye. A new press is required for another call.

```mermaid
stateDiagram-v2
  [*] --> Standby
  Standby --> Connecting: K1
  Connecting --> Connected: Live ready
  Connected --> Chat: Cue done and mic ready
  Chat --> Chat: K2 local snapshot
  Chat --> Farewell: 20 s quiet
  Chat --> Standby: K1
  Connecting --> Standby: K1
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

After speech and work finish, count 20 quiet seconds. With no exchange, count from mic activation. Video, silence packets and the opening reminder do not count as a new turn. Pending transcript classification can add a short grace period. At timeout stop the lens and mic, then request a brief goodbye mentioning the first button.

## State guide

A brief sound in the echo-cancelled input postpones the request for 260 ms. Sustained speech (120 ms), user text, a task or a reply can suppress it. The offer expires three seconds after the mic opens. The sender checks again before dispatch.

On a K1 WebRTC call, speaking before the hello request takes the normal direct path. Once the sender issues the request it keeps a 360 ms lead-in in PSRAM. If a child interrupts, Pikoo silences the unplayed hello and asks Live to yield. The sender waits up to 3.2 seconds for the first audible hello packet. If one arrives in time, the overlap protection runs for 1.6 seconds from that packet. The buffer holds up to 76 capture blocks of 40 ms each. A full buffer starts draining immediately, limiting the added backlog to 3 seconds.

This can delay the first answer. Audio continues at its normal cadence, using silence while waiting. The sender catches up during sustained quiet, preserves speech marked by the audio front end, and discards pending audio on hangup or a change of microphone stream. Nothing is replayed, saved to disk or sent to an additional service. Test recognition separately from local audio delivery.

The Audio Board warms the converter and audio front end during the connected cue. Live capture and real microphone uploads stay off during that cue. Four synthetic blocks of silence on both channels prime the echo canceller. The processor discards the corresponding number of output samples. If only one complete capture block is ready at startup, the sender allows up to one 40 ms tick to absorb the 32 ms capture cadence. A later gap resumes on the next available block. Test by hanging up mid-word, calling again in silence, then speaking immediately on a fresh call.

On the video build each I²S descriptor holds 160 stereo frames. The front end takes 512 at a time. The [capture adapter](../firmware/plugins/audio/include/pikoo_audio_slots.hpp) reads whole descriptors and carries the remaining frames into the next block. This keeps the driver from discarding a partially read descriptor when its queue gets busy. A fresh microphone start or failed read invalidates the remainder.

On RX start either ADC channel can produce an isolated spike. For each channel the adapter compares only the first sample with the next millisecond already in the buffer. If it exceeds eight times the peak there, subject to a noise floor, it uses the next sample on that channel. This preserves sustained speech, the other channel and the original timing.

### When two voices overlap

Once capture is running, the sender can use up to 24 ms of the current 40 ms tick for a late microphone block. It continues to service incoming audio and controls in the meantime. Buffered speech goes out on schedule and the next deadline stays fixed.

In Mandarin calls, Live can answer a clear, everyday spoken question directly. Personal data, memory, lists and device controls still require delegation and verification. On the round board, Mandarin Live calls ask for a short clarification when a key word is unclear, including a softly spoken name, number or negation. Audio delivery, the input transcript and the answer are three distinct checks.

Before resampling, the sender gently boosts the voice band around 340 Hz. The interruption detector measures the original level. While the greeting is pending, a weak high-frequency sound alone has limited gain and cannot cancel the greeting locally. The consonant still travels with the rest of the utterance. Test both a quiet room and a short question that begins during the hello.

For loud input, the device scales both microphone and echo reference by the same factor before echo cancellation. This leaves headroom for vowel peaks. The peak limiter leaves quieter blocks unchanged.

The Live greeting and ordinary replies use the same playback path at the selected speaker volume. The device resamples when needed, without a separate voice filter or automatic volume reduction during overlap. The echo canceller receives the speaker reference throughout playback. A detected interruption can still stop the greeting.

In a quiet gap, if the input is dominated by a high-frequency consonant such as the start of 四, the device mixes a small shifted component into the original signal before reducing the sample rate. The added component has a gain limit of 1.85 and a level target of 50 PCM units before mixing. This keeps the consonant audible without overpowering the vowel. The limit leaves the original signal intact.

The capture task passes the reference level for each 512-sample block to the audio processor. The processor accounts for the front end's one-block delay. A missing block, unexpected size or new call invalidates the old alignment. The normal echo path stays available. Test both quiet and interrupted playback using the [hardware checklist](stability.md#checking-an-interruption).

Live can deliver the beginning of a sentence after a later syllable. For local context, Pikoo orders fragments by their media times within the same turn. Equal or missing timestamps preserve arrival order. A decision still covers only its original prefix. This improves local recall and tool input. It cannot change what the remote voice model already heard.

## Reconnection and errors

Check [the trace](stability.md). A missing optional hello is compatible with a healthy call. A transport loss ends this session. A library reading needs a separate selection and short K1 confirmation and uses no microphone. Wake testing stays local. The other boards keep their own policies.

## What happens after hang-up

Revoke capture and the current picture grant before the sender waits for `session.closed`. The closing pump can send generated silence while it waits for up to 15 seconds. It cannot reopen the microphone or start a second call. A service can report cumulative seconds before close, at close or neither. Check [the last receipt](usb.md#live-receipts) before the next media request. A delayed receipt is independent of the 20-second quiet timer.
