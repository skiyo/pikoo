# 故障排查

[English](troubleshooting.md) | **简体中文** · [文档目录](README.zh-CN.md)

## 先看具体表现

| 现象 | 先对照什么 |
|---|---|
| 孩子说“Hi, Pikoo”后没听到问候 | 双眼板试 BOOT，圆板试 K2。按键能唤醒时，检查静音与[唤醒检测](../models/hi-pikoo/README.zh-CN.md)。漏唤醒和服务连接失败要分开排查。 |
| 可以聊天，却不能眨眼 | 确认使用的是双眼板、显示已就绪且[能力列表](capabilities.zh-CN.md)中有 `eyes`。圆板显示状态面板。 |
| 看到照片但没有听到答案 | 先看 `photo_stage`，分清[复核、传输和播报](#照片和语音分别排查)，再决定是否重试。 |
| 模型请求里缺少某个工具 | 对照[插件声明和 Skill](../firmware/plugins/README.zh-CN.md)、板型开关与最近的请求。改动 Skill 后要重新构建。 |

从 USB `status` 开始，依次确认板型和构建、插件就绪、网络与时钟、服务鉴权、任务与回执。每次只改一层设置。

### 通话意外结束或找不到保存的内容

| 现象 | 下一步 |
|---|---|
| 安静时突然回铃 | 下次呼叫前抓取 `status` 和 `session trace`。按[诊断指南](stability.zh-CN.md)对照启动编号和唤醒来源。单看模型分数无法定因。 |
| 听到接通音后安静了 | 查看首次错误、两项问候标记，对照 `audio_tx_errors` 与 `audio_rx_errors`。换稳定网络复测，断电后再拆装模块。缺相机时语音应可用。 |
| 明明保存过却没想起来 | 进入 [USB 维护](usb.zh-CN.md)，先看 `memory status`，再用有辨识度的词执行 `memory search TERM`。核对编号和写入回执，记录可能仍在库中。 |
| 数据库检查失败或迁移中断 | 停止写入，保留整机镜像和已校验的迁移前导出。重试前核对[存储恢复步骤](storage.zh-CN.md)，避免将旧槽数据写回。 |
| 保存失败、签名不符或朗读中断 | 用 `files status` 核对授权、剩余空间和原卡。在电脑上私下备份被拒绝的文件，保留校验机制。朗读中断时检查 Live，回[作品库](files.zh-CN.md)重新确认。 |

## 照片和语音分别排查

先用[只读 USB 诊断](usb.zh-CN.md#相机与语音诊断)。每次重新确认识图都可能再次发送照片并产生费用。要保留未保存的画面，先别关闭相机。

| 现象 | 先看什么 | 下一步 |
|---|---|---|
| 取景约 30 秒后消失 | 核对实际刷入的版本。新版没有观看倒计时。连续约 6 秒缺少有效画面或显示故障仍可能关闭相机。 | 检查 `camera_error`、`camera_preview`、屏幕健康状态和首帧，任务恢复后重新打开。 |
| 通话结束，照片还在 | 检查 K2、静音、网络错误和服务端时限。此时 20 秒空闲道别应暂停。 | 想继续说话时用 K2。复核页重新短按 K1 会请求识图。 |
| 停在 `review`，没有发送 | 照片是否完整显示了 600 毫秒？核对 `confirmation_ready` 和模组状态。过早按下无效。 | 先松开双键和触屏。看清照片且确实要发送时，再用新手势确认。 |
| `VISION UNAVAILABLE` 或 `NO VISION` | 查看 `vision_worker`、相机构建和[图像输入支持](configuration.zh-CN.md#按任务选择服务)。 | 使用可处理图片的 Responses 端点。单独测试文字聊天无法验证识图。 |
| `OFFLINE` 或 `VISION NETWORK` | 先看 Wi-Fi 和校时，再查 TLS 与代理。只有 Live 故障时，识图仍可能成功。 | 排查期间保留复核照片，设备不会自动重发。 |
| `NO MEMORY` 或 `SEND TIMEOUT` | 对比 `http_deferred`、内部堆、最大连续块和音频队列错误。25 秒预算包含排队。 | 等其他任务完成后再决定是否重新确认。 |
| `CHECK AUTH`、`VISION BUSY` 或 `VISION FAILED` | 查看 `camera_http_status`。401/403 关联视觉服务授权，429 表示限流。2xx 响应也可能缺少可用文字。 | 私下核对 LLM 端点和返回格式，避免反复确认。 |
| 识图有文字，没声音或说完不能追问 | 查看 `vision_offered` → `vision_accepted` → `vision_audio_ms` → `vision_drained` → `chat`（独立识图）。 | 提交后 15 秒内，缺回执记为 `vision_ack_timeout`，有回执但没确认声音记为 `vision_audio_timeout`。首音后 30 秒仍未排空记为 `vision_drain_timeout`，再看 `vision_pending_pcm` 和 `vision_quiet_ms`。`vision_live_error` 表示服务异常。留在结果页短按 K2 可以重新通话，无需重传照片。 |
| 语音要求熄屏没有生效 | 相机开启时 `display_power` 会返回 `busy`，通话仍可继续。 | 先[关闭相机](camera.zh-CN.md#按键触屏与时限)，再请求熄屏。 |

本地保存成功不能证明照片已经送去识别。屏幕显示答案也不能证明 SD 卡写入成功。[核对本机文件](files.zh-CN.md)。

## 采集可安全分享的状态

```sh
python -m serial.tools.list_ports
python tools/device.py diagnose --port PORT --command status
```

先记下板型、固件版本、状态码和 `PIKOO_EXTENSIONS`。脱敏后再分享。关闭占用串口的监视器。

1. **板型、装配与插件。** 核对板型和镜像提交，然后看 `drivers` 中的实例、驱动和型号，再读 `interaction_preset`、`display_view` 以及插件状态。`absent` 查构建。`disabled` 查自身与依赖开关、USB 覆盖和 `device.json`。`unavailable` 查接线、初始化和插卡。SPI 屏报告 `ready` 之后仍需看实物。
2. **网络与时钟**　Wi-Fi 的 `needs_config` 提示填入网络配置，`connecting` 时查 SSID、信号和地址分配。联网后检查设备时间与证书；离线内核可以先用 USB 记忆流程单独验证。
3. **服务与工具**　按故障所在的 Live、LLM 或 Search 查 URL、模型、凭证与权限。设备的 `*_configured` 只能确认配置状态。对硬件动作核对执行回执；当前增益、已生效和已保存应分别读回。

| 现象 | 检查内容 | 下一步 |
|---|---|---|
| `agent state` 或 `agent capabilities` 没有回执 | 确认静音待机和串口归属 | 在当前监视器查找 `PIKOO_DEVICE`，也可使用 [USB 终端](firmware.zh-CN.md)。 |
| `permission_denied` | 最新发言、目标动作和确认 | 直接说出自己的需求。引用内容不能授权。[授权规则](capabilities.zh-CN.md) |
| `unknown_tool` 或 `capability_unavailable` | 镜像、插件开关和实时状态 | 对照能力与状态。选择和执行之间工具可能变得不可用。 |
| `persistence_failed` | `applied`、`saved` 及实际设置 | 再次相对调节前先读状态，重启后复查。 |
| `memory_full` 或 `storage_full` | 检查数据库和回滚日志空间 | [先备份](firmware.zh-CN.md)，按 ID 找出目标，仅删除确认的条目。 |
| `city_required`、`clock_unsynced` 或 `weather_unverified` | 城市、时钟、来源日期 | 指定城市、同步时钟并核实来源。天气任务最多用时 60 秒。 |
| `not_probed` 或复核时无法发送 | 首帧、复核照片及 `confirmation_ready` | [等待完整复核画面](camera.zh-CN.md)，请求失败后须重新确认。 |
| 没有 USB 端口 | 数据线、直连、供电、系统权限 | 重新列端口，更换已知可传数据的线，检查供电 |
| 有端口但占用或超时 | 是否被监视器或其他程序打开 | 关闭竞争程序，只保留一个维护进程，复位后重查端口 |
| `MIC OFF` | USB 导出或配置后是否保持静音 | 发送 `unmute`，不用重编译 |
| `USB SETUP` | 配置缺失或无效 | 本地校验 JSON，执行 `configure`，查询状态 |
| Wi-Fi 连接失败 | 2.4 GHz、名称、密码、信号、访问限制 | 修正配置，在普通可访问网络下验证 |
| TLS 错误 | 地址主机名、证书链、设备时间、网络 | 修复证书与连接，不能关闭证书校验 |
| HTTP 401/403 | 哪个服务失败、密钥与模型权限 | 只修正对应服务配置，再重试 |
| HTTP 429 | 限流或额度 | 检查服务商用量，等待退避，不连续手动重试 |
| 能聊天但工具失败 | 独立 LLM 地址、密钥、模型、函数调用 | 查看后端错误，先试只读清单请求 |
| `search_unavailable` | 搜索设置、服务状态和网络 | 检查 `search.enabled`、独立密钥和协议后再试 |
| 不能读网页 | Tavily 提取能力、同源地址、HTTPS 目标 | 检查 `extract_url`，其他适配器不提供任意网页读取 |
| 说话断续 | Wi-Fi 抖动、帧错误、播放队列、堆内存 | 降低并发负载，记录计数器，以低音量测试 |
| 扬声器无声 | 静音、音量、接线、供电 | 核对硬件并取消静音，合适时再做声音测试 |
| 聊天时屏幕黑了 | `screen_sleep` 和 `brightness_percent` | 先说“打开屏幕”，再调节亮度。 |
| 身体指令未生效 | 实际回执、Live 转交和推理错误 | 重试前查询实际状态；相对调整重试复用 USB 调用 ID |
| 双眼方向不对 | 已保存的安装方向 | 使用 `rotate 90` 或 `rotate 270`（DualEye），圆板另支持 `rotate 0` 与 `rotate 180` |
| 圆板 K1 长按显示 `CAMERA NOT READY` | 查看 `camera`、`camera_error`、屏幕就绪和亮度 | 断电后核对 J3 排线和模组。用 `button check` 可验证实体键 |
| 对话后无法取景 | 查 USB 日志，确认是否有 `cam_dma_config` 申请 16384 字节失败 | 使用 `CONFIG_CAMERA_PSRAM_DMA=y`。旧构建目录可能保留旧值，设置 `PIKOO_BUILD_DIR` 指向新目录，安装器也使用该目录。 |
| USB 供电但屏幕没有 USB 图标 | `display_usb_host`、线缆数据能力、背屏亮度 | 用数据线直连电脑验证图标。充电看板载指示灯 |
| 卡未挂载 | `sd`、`sd_error`、`sd_busy` | 启用 `sd`，等挂载完成后复查状态 |
| 安装提示备份不一致 | 备份是否对应设备当前内容 | 停止写入；确需更新时保留原备份并重新完整备份 |
| 升级提示分区不匹配 | 镜像与设备布局是否一致 | 按已备份的首次安装流程处理 |

## USB 传输被拒绝

传输要求设备处于静音待机且没有上传，工具发送数据前会自动请求该状态。被拒绝或超时时，先查询状态、排除串口占用，再检查固件兼容性。旧 v2 快照最多 48 KiB。新版导出和恢复请使用专门的传输工具。导出目标必须是新文件。导入和忘记配置后需要重启。

## 唤醒与音频诊断

先在 `status` 核对板型和 `PIKOO_EXTENSIONS`。Audio Board 要确认音频和唤醒已就绪。电池冷开机或待机时喊「Hi, Pikoo」，再等 Live 就绪。断线后本地相机仍可操作。想保留相机并重新通话，短按 K2。要恢复本地唤醒检测，先关闭相机。待机时通过 USB 发送 `button check`，然后在 15 秒内分别按 K1、K2。`PIKOO_BUTTON` 只报告对话键和相机键的变化（1 短按、3 长按），不会执行操作。查看 `conversation_key_ready`、`camera_key_ready`、`last_key_action`、`photo_stage` 和 `confirmation_ready` 核对状态。用 `button check off` 可提前结束。插着 USB-C 时，电池 ON/OFF 拨杆只切换电池连接。触控或显示异常时核对 SKU 30499、方向和 `touch check`。SPI 屏断开时驱动仍可能报告就绪。下面的唤醒检查适用于 DualEye。

在安静环境、自然距离下说完整的“Hi, Pikoo”。短按唤醒可以帮助区分唤醒检测问题与网络对话问题。反复大声喊、盲目改阈值或仅播放合成语音，都不能证明自然唤醒可靠性。检查麦克风开孔、扬声器接线和装壳声学效果。声音测试应单独安排，普通桌面检查保持静默。

声音断续时，记录是否出现欠载、发送帧错误、重连和堆内存不足。桌面测试延迟不等于真实 Wi-Fi 下的服务延迟；眼睛在动或 HTTP 请求成功不能单独证明音频链路已经修复。

## 恢复与反馈

复位后若 USB 名称改变，应重新选择端口。完整 Flash 恢复会覆盖配置和数据，仅用于恢复，不是日常升级方式，见[固件指南](firmware.zh-CN.md)。持续异常时提交准确步骤、板型、构建身份和脱敏诊断。预期行为见 [FAQ](faq.zh-CN.md)，私密漏洞报告见[安全说明](../SECURITY.zh-CN.md)。

[任务记忆和本机文件](storage.zh-CN.md)
