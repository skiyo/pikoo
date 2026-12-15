# Audio Board connection sounds · 圆板连接提示音

[Documentation](../../../../docs/README.md) · [文档目录](../../../../docs/README.zh-CN.md)

After “Hi, Pikoo” or a one-second K1 hold, these cues help a child tell when Pikoo is connecting and when Live is ready. Wait for the greeting to finish before asking a question. [Local wake](../../../../models/hi-pikoo/README.md) · [Session Skill](../SKILL.md)

喊“Hi, Pikoo”或长按 K1 一秒 后，孩子可以听提示音判断设备正在连接，还是 Live 已接通。等问候结束再提问。[本地唤醒](../../../../models/hi-pikoo/README.zh-CN.md) · [会话 Skill](../SKILL.md)

The preset embeds two synthesized, nonverbal cues as mono 16 kHz signed little-endian PCM16.

| File | When it plays |
|---|---|
| `round_ringback.pcm` | One second of 450 Hz ringback every five seconds while connecting |
| `round_connected.pcm` | Three notes when the Live session is ready |

The configured Live voice delivers the greeting, conversation, photo answer and idle farewell. No spoken fallback is embedded. See [Session lifecycle](../../../../docs/conversation-lifecycle.md) · [会话时序](../../../../docs/conversation-lifecycle.zh-CN.md).

[Audio Board controls](../../../../docs/audio-board.md) · [圆板操作](../../../../docs/audio-board.zh-CN.md)

圆板固件内置两段非语音提示音，格式为单声道 16 kHz 有符号小端 PCM16。连接时每五秒播放一秒 450 Hz 回铃音，Live 就绪后播放三音接通提示。问候、对话、识图结果和空闲道别由 Live 播报。

If the last thing you heard was the cue, check the [first failure and greeting flags](../../../../docs/stability.md). The microphone stays closed during greeting. A library read starts only after local confirmation.

若最后只听到接通音，请核对[首次错误与问候标记](../../../../docs/stability.zh-CN.md)。问候结束前麦克风保持关闭。作品朗读需另行本机确认。
