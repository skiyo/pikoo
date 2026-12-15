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
    Chat --> Farewell : 超时无交流
    Farewell --> Cooldown : 播完或超时
    Chat --> Standby : 长按 K2 或断线
    Chat --> Muted : 静音
    Muted --> Standby : USB unmute
```

圆板 `camera_companion` 的常用入口如下。

| 入口 | 顺序 |
|---|---|
| 电池供电冷开机 | 连接时回铃，Live 就绪后播接通音，等 Live 问候播完再开麦 |
| 待机时短按 K2 或喊「Hi, Pikoo」 | 共用回铃、接通音和 Live 问候流程，摄像头保持关闭 |
| 待机时长按 K1 | 打开本地取景，保持停麦。短按 K2 可在取景时加入对话 |

接通音仅表示 Live 已启动。从拨号至收到有效的 `session.started` 共用 20 秒，包含 Wi-Fi、校时、代理、TLS 及 WebSocket 握手。握手成功不会重置计时。接通音和问候各自计时。问候失败时保持停麦，退出后等待下一次明确唤醒。退出时唤醒检测有 500 毫秒保护期，并避开本地提示音。单独确认的[作品朗读](files.zh-CN.md)使用 `file_read` 连接，麦克风保持关闭。

[相机](camera.zh-CN.md)打开时暂停 45 秒空闲道别，关闭后重新计时。已有通话在拍摄和复核时继续传输音频。长按 K2 只挂断语音，相机仍可显示等待中的识图结果。只有新的实体确认可以发送 JPEG。从独立取景确认识图还允许并行准备 Live，答案播放排空前只传合成静音。

圆板进入收听后连续 45 秒无有效交流，且当前用户发言、播报和任务结束后，先停麦，再由 Live 道别，播完断开。接通音独立限时 3 秒。问候首个有效音频最多等 10 秒，从首个有效音频开始，播放和排空最多用 10 秒。道别限时 10 秒。最近输入尚待判定时，最多再留 3 秒。计入建连、问候和道别后，无人说话的一轮也可能超过一分钟。问候和道别期间只向 Live 发送合成静音帧，连接时间仍计入会话。断网或超时没有本地人声兜底。直接断电无法道别。待机关闭 Wi-Fi、屏幕和灯环，唤醒音频仅在本地处理。DualEye 使用 `companion` 和 60 秒空闲超时。显式结束清理短期上下文，普通休眠时在 RAM 最多保留 5 分钟。

## 状态说明

| 状态 | 音频与网络行为 | 用户操作 |
|---|---|---|
| 未配置 | 不建立语音会话 | USB 写入配置 |
| 待机 | 唤醒音频留在本地。圆板关闭 Wi-Fi、屏幕和灯环 | 喊「Hi, Pikoo」。DualEye 可按 BOOT，圆板短按 K2 聊天或长按 K1 取景 |
| 连接中／问候 | 圆板先播非人声音效，Live 问候期间只发送合成静音帧 | 等问候播完，失败时查状态 |
| 活动会话 | 按事件采集、上传与播放 | 提问、追问、插话 |
| 告别 | 圆板超时先停麦，等待 Live 道别 | 断网或超时直接待机 |
| 静音 | 关闭采集上传，清空队列 | DualEye 长按 BOOT，或 USB `unmute` |

取消同时包含后端结果标识失效和播放代次改变，防止旧网络结果或排队音频出现在新一轮中。取消不会撤回此前已完成提交的数据修改。

停止播报时仍可继续对话。休眠回到待机。静音同时停止 Live 输入与本地唤醒。`display_power` 只控制屏幕可见性，聊天可以继续。重连或结束会话会清除临时动作，保留已保存的音量与亮度。[双眼板操作](dualeye.zh-CN.md) · [圆板操作](audio-board.zh-CN.md)

## 重连与错误

[冷开机保护和首次断线原因](stability.zh-CN.md)可帮助定位意外拨号。Audio Board 断线或当前阶段超时时关闭会话，短暂提示后回到本地待机。下一次唤醒才重新联网尝试。

DualEye 对可恢复断线会尝试重新建立配置的会话，旧播放不能恢复。永久凭证或配置错误需要修正设置。短暂连接成功不代表音频连续；重复失败应查看脱敏计数器，分别测试“写入前取消”和“写入后断线”。

[操作](usage.zh-CN.md) · [架构](architecture.zh-CN.md) · [故障排查](troubleshooting.zh-CN.md)
