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
