# Camera companion local prompts

These fixed synthetic clips contain no user audio. The spoken clips were generated locally with [Kokoro v1.1-zh](https://huggingface.co/hexgrad/Kokoro-82M-v1.1-zh) (Apache-2.0), voice `zf_001`, speed `0.96`. The built-in name is pronounced 皮酷. The firmware embeds signed 16-bit little-endian PCM at 16 kHz, mono.

| Clip | Script |
|---|---|
| `round_hello.pcm` | 你好，我是皮酷。 |
| `round_awake.pcm` | 我在。 |
| `round_goodbye.pcm` | 如果没有需求，我先退下了。有需要的时候，请喊嗨，皮酷。 |
| `round_ringback.pcm` | One second of synthesized 450 Hz ringback. Firmware allows four seconds of silence before the next ring. |
| `round_connected.pcm` | Synthesized three-note success cue, followed by the reused `round_hello.pcm` greeting in firmware. |

These clips are selected by the `camera_companion` preset and are independent of how the shutter pin is wired. The connection cue and greeting drain before Live capture opens. [Session lifecycle](../../../../docs/conversation-lifecycle.md) · [会话时序](../../../../docs/conversation-lifecycle.zh-CN.md)
