# 会话生命周期

[English](conversation-lifecycle.md) | **简体中文** · [文档目录](README.zh-CN.md)

圆板每次复位都进入待机，长按 K1 一秒开始通话，等问候播完再说话。圆板默认关闭本地“Hi, Pikoo”检测，双眼板保留 BOOT 和本地唤醒。

[会话插件](../firmware/plugins/interaction/)配合板型预设管理语音动作。音频处理独立于后端 HTTP 请求。[ESP32-S3 Core 最小板](local-agent.zh-CN.md)使用 USB 记忆和可选的联网文本任务。

## 圆板语音会话

```mermaid
stateDiagram-v2
    state "待机" as Standby
    state "连接中" as Connecting
    state "问候" as Greeting
    state "聊天" as Chat
    state "识图语音预连接" as Preparing
    state "道别" as Farewell
    state "静音" as Muted
    state "问候播放排空" as Drain
    state "提示音保护期" as Cooldown
    state "接通音" as Cue
    state "停麦并提示失败" as Offline
    [*] --> Standby
    Standby --> Connecting : 长按 K1 或可选本地唤醒
    Connecting --> Cue : Live 就绪
    Cue --> Greeting : 接通音播完
    Connecting --> Offline : 连接失败
    Cue --> Offline : 播放失败
    Greeting --> Offline : 失败或超时
    Offline --> Cooldown : 停麦并提示失败
    Cooldown --> Standby : 本地提示音结束后保护
    Greeting --> Drain : 收到首个有效音频
    Drain --> Chat : 问候播完排空
    Drain --> Offline : 播放失败或超时
    Chat --> Chat : 插话打断当前回复
    Chat --> Chat : 拍照与复核保留通话
    Standby --> Preparing : 独立确认识图
    Preparing --> Chat : 答案播放排空
    Preparing --> Standby : 取消或失败
    Chat --> Farewell : 空闲 20 秒
    Farewell --> Cooldown : 播完或超时
    Chat --> Standby : 长按 K1 或断线
    Chat --> Muted : 静音
    Muted --> Standby : USB unmute
```

### 三种进入语音的方式

| 入口 | 会听见什么 | 什么时候上传真实声音 |
|---|---|---|
| 长按 K1 或使用已启用的本地唤醒 | 回铃、接通音和问候 | 问候排空后 |
| 长按 K2，短按 K3 拍照，复核后点 ✓ 或再短按 K3 | 独立识图成功后直接播报 | 播报排空后 |
| 确认[作品朗读](files.zh-CN.md) | 听到所选作品的正文 | 朗读期间保持停麦。 |

拍摄与复核期间已有通话继续，独立取景只在本机进行。[两种拍照时序](parallel-vision.zh-CN.md)

### 现在是哪一段在计时

| 阶段 | 时限与下一步 |
|---|---|
| 普通拨号 | 从发起至有效 `session.started` 共 20 秒，包含 Wi-Fi、校时、代理、TLS 和 WebSocket 升级。升级不会重置计时。 |
| 接通提示音 | 独立 3 秒。接通音说明会话已启动，后续问候仍可能失败。 |
| Live 问候 | 最多等 10 秒接收有效语音，从第一段有效语音起最多再用 10 秒播放和排空。失败时保持停麦。 |
| 聊天 | 发言、播报和任务结束后计时 20 秒，待判定的转写可多等 3 秒。 |
| 相机 | 取景、复核和结果页不重置计时。已确认的识图等分析与播报完成后重新计时。 |
| 道别 | 先停止真实声音上传，在当前通话中请 Live 道别一次。播放排空后断开，最多等待 10 秒。 |
| 返回待机 | 抑制本地提示音回声，留出 500 毫秒保护期。直接断电无法道别。 |

DualEye 使用 `companion`，空闲时限 60 秒。明确结束会清除近期上下文，普通空闲待机时原文最多在 RAM 保留五分钟。

### 屋里安静后多久挂断

回复在 12:00:00 结束，若没有新交流，约 12:00:20 请求道别。唤醒启用且就绪时会提醒喊“Hi, Pikoo”，否则提醒长按第一个按钮。手动挂断直接结束。

Pikoo 使用 WebSocket。OpenAI 对 GPT-Live 通话[按秒计费](https://developers.openai.com/api/docs/guides/voice-latency-cost?api=live)，静默等待和道别都计入时长。即使开着相机，也可长按 K1 结束通话。已经确认的识图可以单独完成。

## 状态说明

圆板上把 `interaction`、`photo_stage`、`live_open`、`uploading` 放在一起看。同一种语音状态可以对应不同画面。

| 语音状态 | 此时还能做什么 |
|---|---|
| `standby` | 普通待机关闭 Wi-Fi、屏幕和灯环。相机打开时仍可取景、复核。挂断后，已确认的识图请求仍可使用 Wi-Fi。 |
| `connecting`、`connected`、`greeting` | 普通通话先保持停麦，问候期间发送合成静音。 |
| `preparing` | 识图专用的 Live 会话在等待结果或播报。自动路径尚未上传麦克风声音。 |
| `chat` | 可以听、说、插话和拍摄。观察红色麦克风标志和 `uploaded_samples`。 |
| `reading`、`farewell` | 保持停麦。 |
| 静音（`muted=true`） | 停止收音、音频上传和本地唤醒。这是独立于画面的标志，可用 USB `unmute` 恢复。 |

打断播报会保留通话。长按 K1 结束语音，保留相机。停止识图会让对应的视觉请求失效。已经写入的文件和数据变更仍保留。相机打开时，`display_power` 熄屏请求可能返回 `busy`。[双眼板操作](dualeye.zh-CN.md) · [圆板操作](audio-board.zh-CN.md)

## 重连与错误

[冷开机保护和首次断线原因](stability.zh-CN.md)可帮助定位意外拨号。Audio Board 断线或当前阶段超时时关闭会话，短暂提示后回到本地待机。Wi-Fi 仍可用时，已经确认的识图可继续。挂断后要主动开启语音才会再拨号。

DualEye 对可恢复断线会尝试重新建立配置的会话，旧播放不能恢复。永久凭证或配置错误需要修正设置。短暂连接成功不代表音频连续；重复失败应查看脱敏计数器，分别测试“写入前取消”和“写入后断线”。

[操作](usage.zh-CN.md) · [架构](architecture.zh-CN.md) · [故障排查](troubleshooting.zh-CN.md)
