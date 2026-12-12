# 使用 Pikoo

[English](usage.md) | **简体中文**

## 按板型选择操作

- **Audio Board** 长按 K1 打开相机，短按拍照，再短按确认发送。短按 K2 或喊「Hi, Pikoo」唤醒对话。拨到 ON 冷开机也会主动连接。等回铃、接通音和 Live 问候结束后说话。长按 K2 随时退出，静默 30 秒由 Live 道别。若已手动静音，先通过 USB 发 `unmute`。[会话时序](conversation-lifecycle.zh-CN.md)
- **最小 Agent：** 静音时，通过 USB 的 `agent memory` 操作本地记忆，配好服务后用 `agent ask` 发文本任务或搜索。见[板型与外设](hardware-profiles.zh-CN.md)。
- **DualEye：** 使用下列唤醒词和 BOOT 按键操作。

## DualEye 唤醒与 BOOT 按键

配置有效且设备未静音时，说出完整的 **“Hi, Pikoo”**。唤醒检测在本地执行，听到问候后再提问。网络与服务商响应速度会影响就绪时间。默认对话语言是英文，设置 `agent.language: "zh-CN"` 即可使用中文，唤醒词不变。

| 操作 | 效果 |
|---|---|
| 短按 BOOT | 待机时唤醒；回答中停止当前回答 |
| 双击 BOOT | 结束对话并清除短期上下文 |
| 长按 BOOT | 切换麦克风静音 |
| RESET | 重启，保留已保存的配置与数据 |
| 语音插话 | 识别后取消当前任务和排队语音 |
| 说再见 | 播完告别语后回到本地待机 |

自然语言识别可能出错。需要明确停止时，使用 BOOT 或 USB 的 `stop`、`end` 命令。静音会清空播放并关闭会话。DualEye 空闲 60 秒后关闭会话。明确结束会清除短期上下文，普通空闲休眠保留有界上下文。

## 尝试本地工具

静音待机后可通过 USB 在任一板型验证离线显式记忆。关闭其他串口监视器，把示例条目换成设备中尚无的临时文本。重启后若端口变化，重新列出串口再继续。

```sh
python tools/device.py diagnose --port PORT --command mute
python tools/device.py diagnose --port PORT --command 'agent memory {"group":"memory","operation":"add","entry":"bench-check-01"}'
python tools/local-agent-usb.py --port PORT reboot
python tools/device.py diagnose --port PORT --command mute
python tools/device.py diagnose --port PORT --command 'agent memory {"group":"memory","operation":"list"}'
python tools/device.py diagnose --port PORT --command 'agent memory {"group":"memory","operation":"remove","entry":"bench-check-01"}'
python tools/device.py diagnose --port PORT --command 'agent memory {"group":"memory","operation":"list"}'
```

核对重启后的第一次 `list` 回执有该条目，删除后的列表不含该条目。结果以 `PIKOO_AGENT_MEMORY` 为准。

Wi-Fi、设备时间与 LLM 就绪后，可在静音待机用 USB 发文本请求。搜索还需启用 Search。查看 `PIKOO_AGENT_REPLY` 的内容和来源。

```sh
python tools/device.py diagnose --port PORT --command 'agent ask 搜索 Espressif ESP-IDF 的官方仓库并给出来源'
```

语音会话中也可说「购物清单加上苹果」「读一下清单」「请记住我喜欢简短回答」。网络中断后已提交的本地数据仍会保留，先读回再决定是否重试。清空整组需要确认。见[工具契约](family-tools.zh-CN.md)。

## 语音与 DualEye 双眼指令

两种语音板都支持音量和会话指令。Audio Board 单屏就绪时也能调亮度。双眼指令适用于 DualEye。音量和亮度只在明确要求时调整并保存，微笑、眨眼和视线是临时动作。

| 指令 | 实际行为 |
|---|---|
| “声音大一点／小一点” | 当前芯片增益增加／减少 3 dB，到达边界时如实反馈 |
| “音量调到一半” | 控制档位设为 50%，对应 −25 dB 增益 |
| “眼睛亮一点／暗一点” | 双眼背光同步增加／减少 10 个百分点 |
| “眼睛亮度调到零” | 关闭背光，麦克风和会话继续按原状态运行 |
| “笑一笑／好奇一点／困一点” | 对应表情保持 3 秒，再恢复会话表情 |
| “眨一下眼／眨左眼／眨右眼” | 执行一次双眼或单眼眨眼，约 350 ms |
| “看看左边／右边／前面” | 改变屏幕视线，保持 2 秒后恢复 |
| “别说了” | 停止播放并取消当前回复，仍可继续交流 |
| “休息吧” | 结束会话、闭眼，回到本地唤醒待机 |
| “关闭麦克风” | 停止采集；通过 USB `unmute` 恢复，DualEye 也可长按 BOOT |

左右按人面对屏幕时的视角定义。可以明确指定表情或视线的时长，最多 10 秒；新的同类动作替换旧动作。显式动作优先于自然表情，但麦克风关闭、连接和错误状态仍优先显示。“笑一笑”只改变眼睛；需要笑声时说“笑出声”。双眼是显示器，视线变化不代表看到了物体。

芯片增益范围为 −50～0 dB，0 dB 是最高设置，不是静音。音量百分比是控制档位，不是实际声压比例或耳边分贝。新设备默认 −24 dB，升级会保留已有设置。背光范围 0～100%；关灯后仍可唤醒并说“把眼睛亮度调到百分之百”。调低音量或亮度都不会关闭麦克风。

## USB 设置与恢复

语音服务不可用时，可通过 USB 查询实际状态或恢复亮度：

```sh
python tools/body.py --port PORT body_get_state
python tools/body.py --port PORT body_set_audio '{"gain_db":-24}'
python tools/body.py --port PORT body_set_display '{"percent":100}'
python tools/device.py diagnose --port PORT --command 'unmute'
python tools/device.py diagnose --port PORT --command 'rotate 90'
```

DualEye 支持 `rotate 90` 和 `rotate 270`。JD9853 单屏增加 `rotate 0` 和 `rotate 180`，其中 90°／270° 为横屏。同分区升级保留音量、亮度和安装方向。屏幕旋转用于安装校准，日常“看左／右”只移动视线。USB 工具与语音共用身体执行器，接口和回执含义见[工具契约](family-tools.zh-CN.md)。

检查屏幕或灯环时，先在 `status` 确认 `drivers` 和 `display_view`。JD9853 背屏的 USB 图标由 `display_usb_host` 表示，只在检测到 USB 数据主机时显示。只供电的连接可以让设备继续运行；充电状态看板载充电灯。 [屏幕与触控检查](hardware-profiles.zh-CN.md#audio-board-147-寸显示)

### 切换插件

```sh
python tools/device.py diagnose --port PORT --command 'extension volume off'
python tools/device.py diagnose --port PORT --command 'extension volume on'
python tools/device.py diagnose --port PORT --command 'extension volume default'
python tools/device.py diagnose --port PORT --command status
```

将 `volume` 换成当前固件已编入的插件 ID。停用音量只关闭增益调节。拔卡前按[存储卡操作](hardware-profiles.zh-CN.md#audio-board-存储卡)卸载。覆盖顺序见[配置参考](configuration.zh-CN.md#插件开关的生效顺序)。

### Audio Board 状态灯环

1.47 寸屏亮着且 Pikoo 待机时，7 颗灯暖白慢呼吸。冰蓝表示正在连接语音或实际播报，薄荷绿表示麦克风正在采音。播报时如果麦克风仍开启，会保留两颗绿灯。淡紫表示已派发的 Agent 任务正在处理。琥珀色亮一次表示静音生效，亮两次表示操作失败。独立充电指示灯由充电电路控制。低亮度时灯环每 4 毫秒刷新一次，在各灯珠之间交错输出相邻亮度，减轻慢呼吸的台阶感。

通过 USB 发送 `rgb status` 可查看当前灯效、实际采音与取景标志，以及最近一次输出的颜色。待机时发送 `rgb test colors`，灯环依次显示红、绿、蓝，再逐颗点亮。还可运行 `rgb test listening`、`rgb test speaking`、`rgb test preview`、`rgb test shutter`、`rgb test review` 和 `rgb test sending`。样例只驱动灯环，5 秒后结束，真实操作启动时会让出，也可用 `rgb test off` 结束。取景、快门和发送灯效跟随相机当前动作。用 `extension rgb off` 可关闭整个灯环，包括麦克风提示。

## 使用边界

对话依赖网络模型服务，本地唤醒和数据存储不代表 ESP 内运行了离线大语言模型。搜索内置在 Agent 中，联网检索需配置服务；配置 Tavily 提取地址后才提供网页读取。活动会话中的语音和文本由对应服务商处理。长期记忆应明确提出，重要清单建议通过 USB 备份。

[常见问题](faq.zh-CN.md) · [故障排查](troubleshooting.zh-CN.md) · [数据备份](firmware.zh-CN.md)

## 摄像头

长按约 1 秒，短按松手生效。聊天时相机默认关闭。

| 状态 | 短按 K1 | 长按 K1 | 短按 K2 |
|---|---|---|---|
| 待机或聊天 | 提示如何开启相机 | 打开取景 | 待机唤醒，连接时取消，播报时打断，收听时刷新计时 |
| 取景 | 首帧上屏后拍摄 | 关闭取景 | 独立取景时加入语音 |
| 复核 | 确认发送 | 回取景重拍 | 取消 |
| 识图中 | 取消 | 退出相机 | 取消 |
| 结果播报 | 回取景 | 关闭相机，保留对话 | 打断播报继续聊 |

1.47 寸横屏右上角固定显示名称、网络和 USB 数据连接状态。聊天时声波居中，收听和播报时随音量起伏。取景和照片复核时，左侧保留完整画面，右侧 92 像素放置操作按钮。点击照片区域不会触发操作。识图答案显示在状态区下方。

取景时点右侧白色快门拍摄，点 × 关闭。复核时右侧 × 取消，回转箭头重拍，绿色对钩确认发送。对钩下方的时钟显示剩余秒数。照片完整上屏 600 毫秒后再重新按下 K1。双键同时按下禁止发送。长按 K2 全局退出。取景和复核各 30 秒超时。独立拍照取消后回待机，聊天中拍照取消后恢复对话。识图超时 25 秒，失败保留照片，需再次确认。

横屏预览为 320 × 240，目标每秒最多 5 帧。拍照先尝试 1024 × 768，必要时在进入复核前降至 640 × 480。复核与发送使用同一份 JPEG，上限 256 KiB。照片保留在内存，缺卡也能拍和识图。拍照前识别到与画面有关的最近一个问题时，Pikoo 用它提问，否则请模型简短描述画面。发送需要 Wi-Fi，以及 `llm` 中支持图像输入的 Responses 模型。

设备在第一次拍照或取景时探测相机。USB `status` 可以查看 `photo_stage`、`camera_error` 和取景、拍摄、确认请求的计数。用 `extension camera off` 停用已编入的相机，`default` 恢复配置的启动选项。 [会话时序](conversation-lifecycle.zh-CN.md)

## Agent 3.0 语音操作

聊天中说「打开摄像头」开始本地取景。「拍一张」或「帮我看看这本书」会等待画面稳定，再停麦并拍摄。复核画面完整显示 600 毫秒后，短按 K1 或点确认才发送。长按 K1 重拍，短按 K2 取消。30 秒未确认自动取消，发送失败需要重新确认。照片不写入 TF 卡。「关闭屏幕」保持聊天，「休息吧」进入待机，「停一下」打断播报。物理电源开关负责断电。
