# Audio Board connection sounds · 圆板连接提示音

[Documentation](../../../../docs/README.md) · [文档目录](../../../../docs/README.zh-CN.md)

Hold K1 one second to call. The two cues distinguish connecting and connected. Speak as soon as the connected cue ends. [Session Skill](../SKILL.md)

长按 K1 一秒拨号。两段提示音分别表示连接中与已接通，接通音结束即可开口。[会话 Skill](../SKILL.md)

The [silent diagnostics](../../../../docs/stability.md#sample-check) bypass these cues. The first audio timestamp records an incoming packet. Audibility needs a separate listening check.

[静音诊断](../../../../docs/stability.zh-CN.md#sample-check)不会播放这些提示音。首包时延只反映收到数据，实际听感需要另行测试。

The preset embeds two synthesized, nonverbal cues as mono 16 kHz signed little-endian PCM16.

| File | When it plays |
|---|---|
| `round_ringback.pcm` | One second of 450 Hz ringback every five seconds while connecting |
| `round_connected.pcm` | Three notes when the Live session is ready |

The configured Live voice delivers the optional greeting, conversation and idle farewell. No spoken fallback is embedded. See [Session lifecycle](../../../../docs/conversation-lifecycle.md) · [会话时序](../../../../docs/conversation-lifecycle.zh-CN.md).

[Audio Board controls](../../../../docs/audio-board.md) · [圆板操作](../../../../docs/audio-board.zh-CN.md)

圆板固件内置两段非语音提示音，格式为单声道 16 kHz 有符号小端 PCM16。连接时每五秒播放一秒 450 Hz 回铃音，Live 就绪后播放三音接通提示。可选招呼、对话和空闲道别由 Live 播报。

After the cue the mic opens immediately. A child speaking first suppresses the optional greeting. Library narration has separate local consent and keeps the mic closed. [Diagnostics](../../../../docs/stability.md)

接通音结束就开麦，孩子先开口会跳过招呼。作品朗读需本机单独确认，朗读期间不开麦。[诊断](../../../../docs/stability.zh-CN.md)
