# 和家人一起使用 Pikoo

[English](usage.md) | **简体中文** · [文档目录](README.zh-CN.md)

配置好语音板后先问一个简短问题，或用下方的 USB 练习。在线对话可能把声音、相关上下文和检索词发送给服务商并产生费用。[记忆指南](context-memory.zh-CN.md)说明重启后还能接续什么。要保留完整创作原文，请看[我的作品](files.zh-CN.md)。

| 活动 | 第一个请求 | 怎样核对 |
|---|---|---|
| 读生词 | “读一下这个词。” | 在圆板上一起复核照片。点 × 可丢弃，决定发送时需要重新进行本机确认。 |
| 表情游戏 | “眨一下左眼。” | 面对双眼板观察左侧屏幕。没有板子时可查看[静态表情示例](dualeye.zh-CN.md#启动预览)。 |
| 准备手工材料 | “把硬纸板加入购物清单。” | 读回完整条目，用完后移除。清单由家人共享。 |
| 本地记忆实验 | 按下方步骤使用 USB。 | 重启后找到相同的记录 ID。 |

建议由家长先检查[服务设置](configuration.zh-CN.md)。语音需要 Wi-Fi 和 Live，调用工具的任务还要配置推理服务。

## 选择板型

圆板的 K1、K2 和触屏操作见[圆板指南](audio-board.zh-CN.md)，BOOT 键和眼睛表情见[双眼板指南](dualeye.zh-CN.md)。以下 USB 练习适用于全部板型。如果 `status` 没有显示 Agent 3，先[检查安装](getting-started.zh-CN.md)。

## 尝试本地工具

**目标**　不用模型验证一条记忆能否跨重启保存。关闭其他串口监视器。使用一条独有的临时文本，每次执行一行命令。

```sh
python tools/device.py diagnose --port PORT --command mute
python tools/device.py diagnose --port PORT --command status
```

等待静音待机。下一条会写入共享记忆，使用稍后能认出的虚构值。

```sh
python tools/device.py diagnose --port PORT --command 'agent memory {"tool":"memory_save","type":"fact","value":"bench-check-01"}'
```

在 `PIKOO_AGENT_MEMORY` 中找 `"saved":true` 并记下本次返回的 `id`，例如 `mem_27`。没看到回执先搜索，避免重复写入。

```sh
python tools/local-agent-usb.py --port PORT reboot
python tools/device.py diagnose --port PORT --command mute
python tools/device.py diagnose --port PORT --command 'agent memory {"tool":"memory_search","query":"bench-check-01"}'
```

重启后等待端口重新出现，必要时用 `python -m serial.tools.list_ports` 重新确认端口名。核对 `entries` 中的 ID 与内容。**只用本次确认的测试 ID 替换 `YOUR_TEST_ID`**，再执行下一条命令。

```sh
python tools/device.py diagnose --port PORT --command 'agent memory {"tool":"memory_forget","id":"YOUR_TEST_ID"}'
python tools/device.py diagnose --port PORT --command 'agent memory {"tool":"memory_search","query":"bench-check-01"}'
```

该 ID 应已消失。搜索按相关度排序，仍可能命中其他条目。删除记录也会清理近期上下文。若删除前就找不到目标 ID，请停止并[排查存储](troubleshooting.zh-CN.md)。

## 清单与偏好

配置 Wi-Fi、校时和 [LLM 服务](configuration.zh-CN.md)后，在静音待机使用 `agent ask`。最小板需要 `--wifi` 构建。语音操作还需配置 Live 并解除静音。

**在线示例。** 请求会发给推理服务，可能产生费用并写入共享购物清单。核对回执，清理时仅移除测试项。

```sh
python tools/device.py diagnose --port PORT --command 'agent ask 在购物清单里加上苹果'
```

| 请求 | 验证方法 |
|---|---|
| “读购物清单。”再说“把购物清单里的苹果换成青苹果。” | 再次读回。替换需准确匹配原条目。 |
| “记住小林喜欢行星。”再问“小林喜欢什么？” | 明确说出名字。共享记忆不识别说话者。 |
| “把小林的偏好更新为喜欢火箭。” | 核对新内容。若匹配多条，先确定具体记录。 |

## 时间、天气和搜索

先问“今天星期几？”日期不符时检查[时区](configuration.zh-CN.md)。问“上海明天会下雨吗？”需要启用 Search。追问“后天会下雨吗？”时可以使用近期对话中的城市。如果没有地点，请提供城市或明确要求保存默认城市。预报支持今天至未来第 14 天。

询问“火星有几颗卫星？帮我找一下 NASA 的资料。”，核对 `PIKOO_AGENT_REPLY` 中的链接。耗时较长时使用[原始串口](firmware.zh-CN.md)。没有来源、缺少城市和未校时的处理方式见[故障排查](troubleshooting.zh-CN.md)。

## 语音与屏幕控制

| 说法 | 设备就绪时的预期行为 |
|---|---|
| “声音大一点”或“小声很多” | +3 或 −6 dB，受配置上限与硬件范围约束 |
| “音量调到一半” | 50% 在应用上限前对应 −25 dB |
| “屏幕亮一点” | 增加 10 个百分点，范围 5%～100% |
| “关掉屏幕” | 通话继续。圆板请先退出相机，否则设备返回 `busy`，屏幕保持开启。 |
| “停一下”“休息吧”“关闭麦克风” | 分别为打断播报、结束对话、停止采集并关闭本地唤醒 |

芯片增益为 −50 至 0 dB，0 dB 为最高档。圆板新装为 −6 dB，双眼板为 −24 dB，均受 `agent.max_volume_db` 限制。升级保留已有设置。档位不能用来测量实际声压。[会话控制](conversation-lifecycle.zh-CN.md) · [工具回执](family-tools.zh-CN.md)

## USB 设置与恢复

关闭其他串口监视器，查询已就绪的语音板或恢复亮度。需要恢复采音时才执行 `unmute`。

```sh
python tools/body.py --port PORT body_get_state
python tools/body.py --port PORT body_set_display '{"percent":100}'
python tools/device.py diagnose --port PORT --command unmute
```

检查 `applied` 与 `saved`。屏幕休眠和亮度独立控制。另见[插件开关](hardware-profiles.zh-CN.md)、[能力查询](capabilities.zh-CN.md)和[备份与恢复](firmware.zh-CN.md)。

### 切换插件

在语音板上测试关闭音量工具前，先记下当前设置。静音待机下用 `off` 停用调节，现有增益不变。每次操作后查看 `PIKOO_EXTENSIONS`。

```sh
python tools/device.py diagnose --port PORT --command 'extension volume off'
python tools/device.py diagnose --port PORT --command status
```

`on` 显式开启插件，`default` 清除 USB 覆盖并恢复[启动设置](configuration.zh-CN.md)。按需要选择下面一条命令恢复。如仍不可用，先核对构建和依赖。

```sh
python tools/device.py diagnose --port PORT --command 'extension volume default'
python tools/device.py diagnose --port PORT --command 'extension volume on'
```

## 摄像头

待机时长按 K1 取景，短按拍照。先试试用 × 丢弃一张。想发下一张时，先检查背景，等照片完整显示 600 毫秒，再短按一次 K1 或点对钩。需要留底时先单独存卡。[相机操作](camera.zh-CN.md)

已在聊天时，等识图的过程中可以继续提问。长按 K2 挂断语音，照片仍在。想停止识图，在发送中短按 K1。相机关闭后，仍在进行的通话重新开始 20 秒空闲计时。[语音和相机怎样配合](parallel-vision.zh-CN.md)
