# How the viewfinder joins Live

**English** · [简体中文](parallel-vision.zh-CN.md) · [Documentation](README.md) · [Camera controls](camera.md)

Use the [controls](audio-board.md) only with a subject safe to share. A call can incur charges.

## From standby

```mermaid
sequenceDiagram
  participant K as K1
  participant S as Session
  participant D as LCD
  participant L as Live
  K->>S: 1 s
  par Local
    S->>D: Preview
  and Network
    S->>L: Connect
  end
  L-->>S: Ready
  S->>S: Cue, then microphone check
  S->>L: Audio
  opt Verified new view
    D-->>S: Published frame
    S->>L: Sampled H.264
  end
  opt Quiet for about 1.5 s
    S->>L: One optional greeting
  end
  K->>S: 1 s
  S->>S: Revoke audio and video
  S->>L: Close
```

## During a call

Control messages, PCMU speech and H.264 video share a peer. The connected cue gates the mic. Only a visible display in chat can offer a new frame. A K2 tap goes to the SD worker. It never requests another frame, a service call or a change of sensor mode. After overload recovery, a new lens generation needs a newly displayed frame.

## Where work crosses a boundary

- [Input](../firmware/plugins/button/include/pikoo_live_keys.hpp) keeps the intent at the initial press. A hold crossing a disconnect cannot start the next call.
- [Preview](../firmware/platform/esp32/main/preview_controller.inc) opens locally. [Lens policy](../firmware/platform/esp32/main/video_lens.inc) grants a revision only when safe.
- [Frame staging](../firmware/platform/esp32/main/live_frames.inc) accepts the 224 × 168 preview or the 320 × 240 fallback in big-endian RGB565 into one encoder slot. Input over 500 ms old is skipped. The target frame age at submission is below 750 ms. Discard frames aged 1,200 ms or more and any frame that has lost permission. A busy slot drops work. Each frame is independently decodable.
- [The sender](../firmware/platform/esp32/main/rtc_sender.inc) handles audio in 40 ms batches. Each batch produces two 20 ms PCMU packets with RTP timestamps 160 samples apart. Each packet is secured and length-prefixed separately. Both normally share one proxy write within that tick. The sender submits video only when time remains. No photo worker, SD archive or visual summary task runs for these frames.
- [Video packetization](../firmware/platform/esp32/main/video_output.hpp) uses the pinned esp_peer 1.5.8 encoder to fragment large H.264 units. It reserves 128 bytes inside the encoder's 1,300-byte budget, moves the 12-byte RTP header over the unused space, then forwards the unmodified payload. Sequence, timestamp and frame-end marker come from the encoder. Only H.264 uses this adapter. Before changing the dependency, rerun both `video check` and the online [transport checks](usb.md).
- If a mute or hang-up cancels the second packet, the sender discards the first one still waiting for the proxy. Its sequence number and timestamp stay consumed. A receiver report can show a gap at shutdown. Check the timing against the user's speech before attributing a missing syllable to it.
- The encoder averages 2 × 2 pixels on its private copy when reducing it to 128 × 96. This reduces the cost of encoding and sending fine texture. The LCD keeps its original image. A submission taking over 40 ms or a frame aged 750 ms or more increases the remote sample interval to 1.5 s until two consecutive on-time submissions. After three consecutive expirations the sharing indicator turns off and sampling slows to once every two seconds. Local preview and audio continue. The next fresh submission under the same permission restores the indicator. This consumes no call retry.
- [Diagnostics](stability.md) separate local rendering, submission to the peer and model comprehension. Network delivery and service response still require physical tests.

<a id="frame-selection"></a>

## How a frame earns a send

Imagine holding up a folded paper plane. The LCD still shows the whole turn as you tilt it. K2 can save the displayed picture at any time during video. Neither action waits for the next remote sample.

1. At ordinary load the encoder inspects at most one picture a second. It compares **the reduced picture**, never the LCD or an album JPEG. [SceneSampler](../firmware/core/include/pikoo_scene_sampler.hpp) splits 128 × 96 into 768 tiles of 4 × 4 pixels. Each tile records mean color and an edge measurement. The two maps use 6,144 bytes in the encoder's PSRAM allocation.
2. Send the first two eligible pictures of each fresh grant. After that, significant local detail, wider motion or a broad color shift merits another picture. The reference advances only after the peer accepts a send under the same grant. A failed or expired attempt cannot hide the next change.
3. For a still scene, skip at most two eligible samples in a row. Request a refresh at the next opportunity once the reference is 2.9 s old. New PLI, NACK or increased peak packet loss requests a refresh sooner. After a slow submission or expiry, the sender bypasses the filter during recovery. The 2–3 Hz diagnostic tiers bypass it as well. A background request can space opportunities two seconds apart, giving a four-second refresh interval for a still image. Audio can still delay or veto any send. There is no delivery deadline on a slow link.
4. On hang-up, revoke permission first. A reused ticket number cannot accept a frame from an earlier generation. The sampler owns no durable data. The next active lens starts with two fresh samples.

```mermaid
flowchart LR
  V[Visible preview] --> C{Eligible sample?}
  V -->|K2 with permission| SD[Local JPEG]
  C -->|Yes| T[Compare reduced tiles]
  T -->|Stable| W[Wait for change or refresh]
  T -->|New view or refresh| H[Encode one keyframe]
  H --> G{Still fresh and allowed?}
  G -->|Yes| P[Submit to peer]
  P -->|Accepted| R[Advance reference]
  G -->|No| D[Discard]
```

### What came from the OpenAI example

We reviewed the [experimental OpenAI ESP32 library](https://github.com/openai/openai-live-esp32/tree/4d7aacd963479d09f14b685946e8e4d0c42b8fa2), especially its [camera and usage guidance](https://github.com/openai/openai-live-esp32/blob/4d7aacd963479d09f14b685946e8e4d0c42b8fa2/docs/core.md). Its ideas about bounded audio buffers, duplicate frames, refreshes and cumulative receipts inform this implementation. Pikoo keeps its own esp_peer transport, proxy route, PCMU, audio settings and one-time connection request. Standby does not obtain a ticket. No new SDK, service or account is required.

See [the counters](usb.md#live-receipts) and [the comparison procedure](stability.md#sample-check).
