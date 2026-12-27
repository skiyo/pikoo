# 故障排查

[English](troubleshooting.md) | **简体中文** · [文档目录](README.zh-CN.md)

## 先看具体表现

| 现象 | 先对照什么 |
|---|---|
| 没听到招呼 | 圆板长按 K1，接通音后即可说话。安静约 1.5 秒后请求一次招呼。检查事件中的 `opening_armed` 和 `opening_skipped`。双眼板可用 BOOT。 |
| 可以聊天，却不能眨眼 | 确认使用的是双眼板、显示已就绪且[能力列表](capabilities.zh-CN.md)中有 `eyes`。圆板显示状态面板。 |
| 有画面但没有回答 | 分别检查[语音、本地画面和提交帧](#照片和语音分别排查)。 |
| 模型请求里缺少某个工具 | 对照[插件声明和 Skill](../firmware/plugins/README.zh-CN.md)、板型开关与最近的请求。改动 Skill 后要重新构建。 |

从 USB `status` 开始，依次确认板型和构建、插件就绪、网络与时钟、服务鉴权、任务与回执。每次只改一层设置。

### 通话意外结束或找不到保存的内容

| 现象 | 下一步 |
|---|---|
| 安静时突然回铃 | 下次呼叫前抓取 `status` 和 `session trace`。按[诊断指南](stability.zh-CN.md)对照启动编号和唤醒来源。单看模型分数无法定因。 |
| 接通后安静 | 看 `microphone_mode`、`uploaded_samples` 和首个故障。只凭没听到问候无法判定失败。 |
| 明明保存过却没想起来 | 进入 [USB 维护](usb.zh-CN.md)，先看 `memory status`，再用有辨识度的词执行 `memory search TERM`。核对编号和写入回执，记录可能仍在库中。 |
| 数据库检查失败或迁移中断 | 停止写入，保留整机镜像和已校验的迁移前导出。重试前核对[存储恢复步骤](storage.zh-CN.md)，避免将旧槽数据写回。 |
| 保存失败、签名不符或朗读中断 | 用 `files status` 核对授权、剩余空间和原卡。在电脑上私下备份被拒绝的文件，保留校验机制。朗读中断时检查 Live，回[作品库](files.zh-CN.md)重新确认。 |

## 照片和语音分别排查

对比同一通话中两次[只读 USB 采样](usb.zh-CN.md)。

| 现象 | 查看 | 下一步 |
| --- | --- | --- |
| K2 没反应 | 是否已进入视频对话，文件服务是否就绪 | 一秒内松手。对照 `camera stats` 和 `files status`。长按、丢采样或卡片不可用时不能延后补拍。 |
| 只有本地取景 | `rtc`、`rtc_permitted`、`rtc_sharing`、`rtc_frames` | 等接通音、新画面显示和新增提交。 |
| 模型还在说上个画面 | 是否有新帧提交 | 物品停留片刻，确认 `rtc_frames` 增长，再问一个不暗示答案的问题。本地拍照不会替 Live 选择某一帧。 |
| 视频停了，语音还在 | 事件中的 `rtc_pressure`、`rtc_voice_only` 或 `rtc_retry` | 已共享的镜头在连续健康五秒后最多重试一次。核对负载和屏幕可见性。 |
| 取景关闭时有 `rtc_pressure` | 对照同一通话的事件时间、`rtc_video_errors` 和 `rtc_video_fault` | −2 表示没有新取景帧，−3 表示处理器持续繁忙，−4 表示编码器不可用，−5 表示编码失败，−6 是旧版连续三帧过期（新版记录 `rtc_stale`，保持本地取景并尝试更新画面），−7 表示传输层拒绝提交。非负值记录资源紧张时的内部可用字节数，还需看音频队列。 |
| 音视频都结束 | `last_disconnect_reason`、`live_quiet_ms` 和音频错误 | 区分手动挂断、空闲道别和故障。不会自动重拨。 |
| 旧照片没有星光 | 检查卡片、签名和 SQLite | 本机[相册](files.zh-CN.md)不会再次提交原图。视频通话没有照片回执。 |

### 说去搜索后屏幕熄灭

先保留现场，对照 `status` 里的 `boot_id` 和运行时间，再采集 `session trace`、`network stats` 与 `heap status`。如果启动编号没变且运行时间持续增长，查看通话是否结束并进入 `standby_idle`。仅凭黑屏无法判断内存耗尽或重启。

按会话编号分别查看。`search_submit` 记录可用毫秒数，`search_http` 记录 HTTP 结果，`search_cancel` 表示取消。结果为 0 时也可能在申请资源时就失败了，要对照搜索请求次数。下一通的 `ticket_http` 属于该次建会。通话中断时看 `rtc_fault_code` 和结束事件。`rtc_peer_eof` 表示媒体流关闭，`rtc_write_timeout` 表示连续写入超时，`rtc_channel_down` 表示数据通道断开。仅凭这些事件无法确定故障具体发生在哪一跳。发送任务在对话中发现故障时会留下反馈报告数和丢包峰值。报告数为零时无法判断送达情况。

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
| `not_probed` | 硬件尚未验证 | 在获准的通话中[检查取景和授权](camera.zh-CN.md)。 |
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
| 待机黑屏但仍发亮 | 先关闭相机和作品库，查看 `screen_sleep`、`backlight_held_low`、`backlight_signal_high` | 按[背光检查](usb.zh-CN.md#复核圆板背光)验证。另在纯电池供电下检查发光位置，区分面板、灯环和充电指示灯。 |
| 聊天时屏幕黑了 | `screen_sleep` 和 `brightness_percent` | 先说“打开屏幕”，再调节亮度。 |
| 身体指令未生效 | 实际回执、Live 转交和推理错误 | 重试前查询实际状态；相对调整重试复用 USB 调用 ID |
| 双眼方向不对 | 已保存的安装方向 | 使用 `rotate 90` 或 `rotate 270`（DualEye），圆板另支持 `rotate 0` 与 `rotate 180` |
| 镜头不可用 | 查 `camera_error`、屏幕就绪状态和亮度 | 断电再检查排线。 |
| 对话后无法取景 | 查 USB 日志，确认是否有 `cam_dma_config` 申请 16384 字节失败 | 使用 `CONFIG_CAMERA_PSRAM_DMA=y`。旧构建目录可能保留旧值，设置 `PIKOO_BUILD_DIR` 指向新目录，安装器也使用该目录。 |
| USB 供电但屏幕没有 USB 图标 | `display_usb_host`、线缆数据能力、背屏亮度 | 用数据线直连电脑验证图标。充电看板载指示灯 |
| 卡未挂载 | `sd`、`sd_error`、`sd_busy` | 启用 `sd`，等挂载完成后复查状态 |
| 安装提示备份不一致 | 备份是否对应设备当前内容 | 停止写入；确需更新时保留原备份并重新完整备份 |
| 升级提示分区不匹配 | 镜像与设备布局是否一致 | 按已备份的首次安装流程处理 |

## USB 传输被拒绝

传输要求设备处于静音待机且没有上传，工具发送数据前会自动请求该状态。被拒绝或超时时，先查询状态、排除串口占用，再检查固件兼容性。旧 v2 快照最多 48 KiB。新版导出和恢复请使用专门的传输工具。导出目标必须是新文件。导入和忘记配置后需要重启。

## 唤醒与音频诊断

在 `status` 中检查板型和 `PIKOO_EXTENSIONS`。圆板 K1 通话可能共享声音和画面并产生费用。本地测试检测器时明确开启唤醒插件并使用 `wake test`。测试结束后再验证通话。双眼板保留 BOOT 和已启用的语音唤醒。

声音断续时，记录是否出现欠载、发送帧错误、重连和堆内存不足。桌面测试延迟不等于真实 Wi-Fi 下的服务延迟；眼睛在动或 HTTP 请求成功不能单独证明音频链路已经修复。

## 恢复与反馈

复位后若 USB 名称改变，应重新选择端口。完整 Flash 恢复会覆盖配置和数据，仅用于恢复，不是日常升级方式，见[固件指南](firmware.zh-CN.md)。持续异常时提交准确步骤、板型、构建身份和脱敏诊断。预期行为见 [FAQ](faq.zh-CN.md)，私密漏洞报告见[安全说明](../SECURITY.zh-CN.md)。

[任务记忆和本机文件](storage.zh-CN.md)
