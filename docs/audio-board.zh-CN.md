# Audio Board v1.1 · 按键与状态

[English](audio-board.md) | **简体中文** · [文档目录](README.zh-CN.md)

> **实验固件隐私提示**　使用 `--live-video` 构建的圆板长按 K1 会同时拨号和开启镜头。接通后会向 Live 发送画面，可能计费。待机长按 K3 打开相册。[查看视频版操作和验收限制](camera.zh-CN.md#live-12-传输实验)。以下常规操作适用于默认构建。

[一起读生词](agent.zh-CN.md)或进行语音对话可以用这块板。K1 管语音，K2 管相机，K3 每次只确认一个动作。[`camera_companion` 板型](../firmware/boards/waveshare-audio-v1.1.json)搭配 OV5640 和 SKU 30499 的 1.47 寸背部触屏。[`camera`](../firmware/plugins/camera/SKILL.md)、[`display`](../firmware/plugins/display/SKILL.md) 和 [`touch`](../firmware/plugins/touch/SKILL.md) 共同支持本机复核。无需插卡。

[核对接线](hardware.zh-CN.md) → [安装匹配的固件](getting-started.zh-CN.md) → [试拍但不发送](camera.zh-CN.md)

[圆板故障追踪与实机验收](stability.zh-CN.md)

## 开始对话

1. [配置 Wi-Fi、Live 和 LLM](configuration.zh-CN.md)。中文对话设 `agent.language` 为 `zh-CN`。首次试音先调低音量，未受上限限制时新装增益为 −6 dB。
2. 电源保持 ON。每次上电或复位都先待机。长按 K1 一秒后松开，听到回铃和接通音后，等 Live 问候播完再说话。
3. 问“现在音量是多少？”对照[设备状态](capabilities.zh-CN.md)。没听到问候时检查静音、网络和服务配置。处于静音待机时，通过 USB 发送 `unmute` 恢复语音。

| 操作 | 日常效果 |
|---|---|
| ON/OFF | 控制电池供电。接着 USB 时拨到 OFF，设备仍可能由 USB 供电。 |
| 长按 K1 一秒 | 开关 Live。连接中取消，通话中立即挂断。 |
| 长按 K2 一秒 | 独立开关相机。 |
| 待机同时长按 K1 + K2 三秒 | [手机扫码配网](configuration.zh-CN.md#wifi-setup)。长按 K2 一秒退出。 |
| 短按 K3 | 拍一张照片，[复核](camera.zh-CN.md)后点 ✓ 或再短按 K3 发送。在作品库只确认当前页的操作。 |

短按 K1、K2 或按住 K3 满一秒均无动作。长按只触发一次。开机压键、组合键或读取异常后先松开全部按键。取景或复核时也会在 20 秒无交流后[道别](conversation-lifecycle.zh-CN.md)。已确认的识图等播报排空后再计时。

## 按当前画面操作

独立打开相机不会启动 Wi-Fi 或收音。确认发送可能产生费用。[开麦时机](parallel-vision.zh-CN.md)

| 页面 | 长按 K1 | 长按 K2 | 短按 K3 | 触屏 |
|---|---|---|---|---|
| 待机 | 开始通话 | 取景 | 忽略 | 熄屏 |
| 通话 | 挂断 | 取景 | 忽略 | 无照片确认 |
| 取景 | 切换语音 | 关闭 | 看到画面后拍照 | 点白圈拍照或打开相册 |
| 拍摄中 | 切换语音 | 取消并关闭 | 忽略 | 等待复核 |
| 复核 | 切换语音 | 丢弃并关闭 | 确认识图 | 点 ✓ 确认识图或点箭头重拍 |
| 发送中 | 切换语音 | 取消并关闭 | 忽略 | × 返回复核 |
| 结果 | 切换语音 | 关闭 | 忽略 | 点相机继续拍照 |
| 相册 | 切换语音 | 退出 | 仅确认页有效 | 点缩略图或左右滑动 |
| 作品库 | 退出并通话 | 退出 | 仅在新授权、朗读或删除确认页有效 | 浏览、翻页、选择或返回 |
| 朗读中 | 停止朗读 | 停止并退出 | 忽略 | × 停止播放 |

照片复核页完整绘制后再等 600 毫秒，用新手势确认。文件操作前先核对标题。详见[相机状态](camera.zh-CN.md)和[文件操作](files.zh-CN.md)。

## 缺少硬件时

| 条件 | 需要实测的降级行为 |
|---|---|
| 无屏幕，不论有无相机 | 保留可用的语音、K1 和灯环。禁止保存和上传照片，无法浏览屏幕文件页。 |
| 无相机 | 按需探测，保留语音和可用显示功能。 |
| 触控读取异常 | 丢弃不可靠手势。K3 确认仍要求模块可核验且当前帧已完整显示。 |
| 缺卡或插件关闭 | 保留 SQLite、语音和确认后的识图，无法写文件。 |
| 唤醒检测不可用 | 改用长按 K1。麦克风和扬声器故障另行验证。 |

## 屏幕、触控与灯环

居中声波随收听或播报音量变化。USB 图标表示检测到数据主机。充电看独立充电灯。方向与触控诊断见[屏幕检查](hardware-profiles.zh-CN.md#audio-board-147-寸显示)。

待机时灯环熄灭。没有通话时，静态复核、结果和相册页面也会让灯环休眠。冰蓝表示正在连接语音或实际播报，薄荷绿表示麦克风正在采音。播报时如果麦克风仍开启，会保留两颗绿灯。淡紫表示已派发的 Agent 任务正在处理。琥珀色亮一次表示静音生效，亮两次表示操作失败。独立充电指示灯由充电电路控制。低亮度时灯环每 4 毫秒刷新一次，在各灯珠之间交错输出相邻亮度，减轻慢呼吸的台阶感。

通过 USB 发送 `rgb status` 可查看当前灯效、实际采音与取景标志，以及最近一次输出的颜色。待机时发送 `rgb test colors`，灯环依次显示红、绿、蓝，再逐颗点亮。还可运行 `rgb test listening`、`rgb test speaking`、`rgb test preview`、`rgb test shutter`、`rgb test review` 和 `rgb test sending`。样例只驱动灯环，5 秒后结束，真实操作启动时会让出，也可用 `rgb test off` 结束。取景、快门和发送灯效跟随相机当前动作。用 `extension rgb off` 可关闭整个灯环，包括麦克风提示。

“关掉待机灯”通过 `rgb_control` 调节装饰灯。采音、取景和发送提示优先显示。查看 `rgb status` 和 `button check` 请用[原始 USB 串口](firmware.zh-CN.md)。

## 可选 microSD

`sd` 默认编入但启动关闭。用 `extension sd on` 和 `extension sd off` [挂载与卸载](hardware-profiles.zh-CN.md#audio-board-存储卡)。等 `sd_busy` 和 `sd_mounted` 都为 false 后再拔卡。未挂载并不能判断卡槽为空。记忆保存在 Flash，识图成功后，原图自动尝试存入已授权的卡。

[相机操作](camera.zh-CN.md) · [故障排查](troubleshooting.zh-CN.md) · [日常任务](usage.zh-CN.md)

[任务记忆和本机文件](storage.zh-CN.md)

## 电池待机

USB 命令 `extension wake default` 恢复启动配置，原厂圆板默认关闭。显式保存的开关优先。只用按键时可用 `extension wake off`，需要持续本地检测时用 `extension wake on`。全局静音独立生效。

相机与作品库关闭、任务完成后，Wi-Fi 停止，面板睡眠，灯环写黑帧后停驱动，音频时钟停止。待机每 50 毫秒一次读取 TCA9555 三键，按下后或工作期间每 5 毫秒一次，消抖 25 毫秒。CPU 在 40～240 MHz 调频，两次扫描之间可自动轻睡眠，RAM 保留。USB 数据连接会阻止自动轻睡眠，方便维护。长时间取景仍会耗电。

[诊断读数](usb.zh-CN.md) · [电池实测](stability.zh-CN.md)
