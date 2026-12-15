# 会话生命周期

[English](conversation-lifecycle.md) | **简体中文** · [文档目录](README.zh-CN.md)

**喊完“Hi, Pikoo”之后会发生什么？** 未静音待机时，[唤醒模型](../models/hi-pikoo/README.zh-CN.md)在本机监听。检测成功后设备请求建立语音会话，等问候结束再提问。孩子也可以按[圆板](audio-board.zh-CN.md)的 K2 或[双眼板](dualeye.zh-CN.md)的 BOOT 进入对话。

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
    [*] --> Connecting : 允许自动拨号的冷开机
    Standby --> Connecting : K2 或本地唤醒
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
    Chat --> Farewell : 相机关闭后空闲
    Farewell --> Cooldown : 播完或超时
    Chat --> Standby : 长按 K2 或断线
    Chat --> Muted : 静音
    Muted --> Standby : USB unmute
```

### 三种进入语音的方式

| 入口 | 会听见什么 | 什么时候上传真实声音 |
|---|---|---|
| 符合条件的上电、普通待机时短按 K2 或喊“Hi, Pikoo” | 回铃、接通音、问候 | 通常等问候播完并排空。问候已出声时可用 K2 打断。 |
| 待机时长按 K1，拍照后确认识图 | 配好语音且播报成功时直接听到答案 | 自动路径等答案播完并排空。准备期间按 K2 表示主动接入对话。 |
| 确认[作品朗读](files.zh-CN.md) | 听到所选作品的正文 | 朗读期间保持停麦。 |

**通话中**拍照沿用原来的语音流，不重复问候。单独用 K1 打开相机时停麦，暂停本地唤醒检测。想说话时短按 K2。[两种拍照时序](parallel-vision.zh-CN.md)

### 现在是哪一段在计时

| 阶段 | 时限与下一步 |
|---|---|
| 普通拨号 | 从发起至有效 `session.started` 共 20 秒，包含 Wi-Fi、校时、代理、TLS 和 WebSocket 升级。升级不会重置计时。 |
| 接通提示音 | 独立 3 秒。接通音说明会话已启动，后续问候仍可能失败。 |
| Live 问候 | 最多等 10 秒接收有效语音，从第一段有效语音起最多再用 10 秒播放和排空。失败时保持停麦。 |
| 聊天 | 相机关闭时，当前发言、播报和任务结束后连续 20 秒无有效交流才道别。待判定的输入可再等 3 秒。 |
| 相机打开 | 取景、拍摄、复核、识图和结果页都暂停空闲道别。关闭相机后重计 20 秒。服务端时限仍可结束通话。[相机故障时限](camera.zh-CN.md#按键触屏与时限)单独计算。 |
| 道别 | 先停止真实声音上传，在当前通话中请 Live 道别一次。播放排空后断开，最多等待 10 秒。 |
| 返回待机 | 抑制本地提示音回声，留出 500 毫秒保护期。直接断电无法道别。 |

DualEye 使用 `companion`，空闲时限 60 秒。明确结束会清除近期上下文，普通空闲待机时原文最多在 RAM 保留五分钟。

### 屋里安静后多久挂断

假设上一句回答在 12:00:00 播完，没有新提问或任务，圆板约在 12:00:20 请求道别。20 秒只计算空闲时间，长回答可以继续播放。Live 使用当前配置的音色和语言。唤醒可用时，会提醒孩子怎么再叫醒 Pikoo，例如“那我先休息啦。需要我的时候，喊一声 Hi, Pikoo 就好。”唤醒不可用时省略这句提醒。播报道别时短按 K2 可以接着聊，主动挂断或静音则直接停止语音。

Pikoo 使用 WebSocket。OpenAI 对 GPT-Live 通话[按秒计费](https://developers.openai.com/api/docs/guides/voice-latency-cost?api=live)，静默等待和道别都计入时长。即使开着相机，也可长按 K2 结束通话。已经确认的识图可以单独完成。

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

打断播报会保留通话。长按 K2 结束语音，保留相机。停止识图会让对应的视觉请求失效。已经写入的文件和数据变更仍保留。相机打开时，`display_power` 熄屏请求可能返回 `busy`。[双眼板操作](dualeye.zh-CN.md) · [圆板操作](audio-board.zh-CN.md)

## 重连与错误

[冷开机保护和首次断线原因](stability.zh-CN.md)可帮助定位意外拨号。Audio Board 断线或当前阶段超时时关闭会话，短暂提示后回到本地待机。Wi-Fi 仍可用时，已经确认的识图可继续。挂断后要主动开启语音才会再拨号。

DualEye 对可恢复断线会尝试重新建立配置的会话，旧播放不能恢复。永久凭证或配置错误需要修正设置。短暂连接成功不代表音频连续；重复失败应查看脱敏计数器，分别测试“写入前取消”和“写入后断线”。

[操作](usage.zh-CN.md) · [架构](architecture.zh-CN.md) · [故障排查](troubleshooting.zh-CN.md)
