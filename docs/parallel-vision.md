# How the viewfinder joins Live

**English** · [简体中文](parallel-vision.zh-CN.md) · [Documentation](README.md) · [Camera controls](camera.md)

Use the [controls](audio-board.md) only with a subject safe to share. A call can incur charges.

## From standby

```mermaid
sequenceDiagram
  participant K as K3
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
  opt Quiet for 3 s
    S->>L: One optional greeting
  end
  K->>S: 1 s
  S->>S: Revoke audio and video
  S->>L: Close
```

## During a call

Control messages, PCMU speech and H.264 video use the same peer. The connected cue gates the mic. New preview pixels become eligible only in chat with a visible display. K2 stops the lens without changing the call. The Agent receives a reminder to treat old frames as history. A new lens generation needs a new displayed frame.

## Where work crosses a boundary

- [Input](../firmware/plugins/button/include/pikoo_live_keys.hpp) keeps the intent at the initial press. A hold crossing a disconnect cannot start the next call.
- [Preview](../firmware/platform/esp32/main/preview_controller.inc) opens locally. [Lens policy](../firmware/platform/esp32/main/video_lens.inc) grants a revision only when safe.
- [Frame staging](../firmware/platform/esp32/main/live_frames.inc) accepts the 224 × 168 LCD raster into one encoder slot. Input over 500 ms old is skipped. Encoded data must be under 750 ms old and still permitted at submission. A busy slot drops work. Each frame is independently decodable.
- [The sender](../firmware/platform/esp32/main/rtc_sender.inc) prioritizes audio at 40 ms intervals. The loop only offers video when time remains. No photo worker, SD archive or visual summary task runs for these frames.
- The encoder averages 2 × 2 pixels on its private copy when reducing it to 128 × 96. This reduces the cost of encoding and sending fine texture. The LCD keeps its original image. A successful submission over 40 ms or an expired frame increases the remote sample interval to 1.5 s until two consecutive on-time submissions. A slow success keeps the lens open and preserves the automatic retry.
- [Diagnostics](stability.md) separate local rendering, submission to the peer and model comprehension. Network delivery and service response still require physical tests.
