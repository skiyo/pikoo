# Audio Board v1.1 · 按键与状态

[English](audio-board.md) | **简体中文** · [文档目录](README.zh-CN.md)

[一起读生词](agent.zh-CN.md)或进行语音对话可以用这块板。K2 管对话，K1 管相机。[`camera_companion` 板型](../firmware/boards/waveshare-audio-v1.1.json)搭配 OV5640 和 SKU 30499 的 1.47 寸背部触屏。[`camera`](../firmware/plugins/camera/SKILL.md)、[`display`](../firmware/plugins/display/SKILL.md) 和 [`touch`](../firmware/plugins/touch/SKILL.md) 共同支持本机复核。无需插卡。

[核对接线](hardware.zh-CN.md) → [安装匹配的固件](getting-started.zh-CN.md) → [试拍但不发送](camera.zh-CN.md)

[圆板故障追踪与实机验收](stability.zh-CN.md)

## 开始对话

1. [配置 Wi-Fi、Live 和 LLM](configuration.zh-CN.md)。中文对话设 `agent.language` 为 `zh-CN`。首次试音先调低音量，未受上限限制时新装增益为 −6 dB。
2. 电池供电时拨到 ON 冷开机。待机时短按 K2 或喊 “Hi, Pikoo”。听到回铃和接通音后，等 Live 问候播完再说话。
3. 问“现在音量是多少？”对照[设备状态](capabilities.zh-CN.md)。没听到问候时检查静音、网络和服务配置。处于静音待机时，通过 USB 发送 `unmute` 恢复语音。

| 操作 | 日常效果 |
|---|---|
| ON/OFF | 控制电池供电。接着 USB 时拨到 OFF，设备仍可能由 USB 供电。 |
| 短按 K2 | 根据状态唤醒、取消连接、打断播报或刷新收听计时 |
| 长按 K2 | 退出到待机，相机操作中也可用 |
| 长按 K1 再短按 | 打开本地取景，看到首帧后拍照。[复核照片](camera.zh-CN.md)再决定是否发送。 |

连续 30 秒无有效交流且语音和任务都已结束时，Live 可播报道别。待机关闭屏幕、灯环和 Wi-Fi，未静音且启用唤醒时仍在本地检测唤醒词。[会话时序](conversation-lifecycle.zh-CN.md)

## 屏幕、触控与灯环

居中声波随收听或播报音量变化。USB 图标表示检测到数据主机。充电看独立充电灯。方向与触控诊断见[屏幕检查](hardware-profiles.zh-CN.md#audio-board-147-寸显示)。

1.47 寸屏亮着且 Pikoo 待机时，7 颗灯暖白慢呼吸。冰蓝表示正在连接语音或实际播报，薄荷绿表示麦克风正在采音。播报时如果麦克风仍开启，会保留两颗绿灯。淡紫表示已派发的 Agent 任务正在处理。琥珀色亮一次表示静音生效，亮两次表示操作失败。独立充电指示灯由充电电路控制。低亮度时灯环每 4 毫秒刷新一次，在各灯珠之间交错输出相邻亮度，减轻慢呼吸的台阶感。

通过 USB 发送 `rgb status` 可查看当前灯效、实际采音与取景标志，以及最近一次输出的颜色。待机时发送 `rgb test colors`，灯环依次显示红、绿、蓝，再逐颗点亮。还可运行 `rgb test listening`、`rgb test speaking`、`rgb test preview`、`rgb test shutter`、`rgb test review` 和 `rgb test sending`。样例只驱动灯环，5 秒后结束，真实操作启动时会让出，也可用 `rgb test off` 结束。取景、快门和发送灯效跟随相机当前动作。用 `extension rgb off` 可关闭整个灯环，包括麦克风提示。

“关掉待机灯”通过 `rgb_control` 调节装饰灯。采音、取景和发送提示优先显示。查看 `rgb status` 和 `button check` 请用[原始 USB 串口](firmware.zh-CN.md)。

## 可选 microSD

`sd` 默认编入但启动关闭。用 `extension sd on` 和 `extension sd off` [挂载与卸载](hardware-profiles.zh-CN.md#audio-board-存储卡)。等 `sd_busy` 和 `sd_mounted` 都为 false 后再拔卡。未挂载并不能判断卡槽为空。记忆保存在 Flash，照片可以单独保存到卡。

[相机操作](camera.zh-CN.md) · [故障排查](troubleshooting.zh-CN.md) · [日常任务](usage.zh-CN.md)

[任务记忆和本机文件](storage.zh-CN.md)
