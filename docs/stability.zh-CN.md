# 圆板故障追踪与实机验收

[English](stability.md) | **简体中文** · [圆板操作](audio-board.zh-CN.md) · [固件维护](firmware.zh-CN.md) · [文档目录](README.zh-CN.md)

适用于 `waveshare-audio-v1.1` 和 `camera_companion`。保留单模型、三帧均分和 `679/768` 阈值。下列行为需要在实际使用的板子、供电方式和外壳上验证。

## 出现意外拨号或接通后断开

先记下时间、供电方式和听到的声音。保持设备通电，尽量在下一次唤醒前运行两条只读命令。用真实串口名替换 PORT。如果已打开项目监视器，在监视器窗口查看回执。

```sh
python tools/device.py diagnose --port PORT --command status
python tools/device.py diagnose --port PORT --command 'session trace'
```

`PIKOO_EXTENSIONS` 给出当前状态和最后一次会话摘要。`PIKOO_SESSION` 逐行返回本次启动最近 64 条事件，时间为开机后毫秒。事件包含固定标签、时间和数值。这里不保留声音、图像、对话、服务地址或凭证。不要把原始串口日志、家庭快照或整机备份上传到公开问题中。

### 怎样读一组回执

以下虚构片段表示一次 K2 唤醒。问候请求已经发出，在截止时间前仍未收到有效语音。`file_read` 表示用户确认朗读作品后发起会话。安静环境下自行拨号，以及拆掉模块后接通即断开，两个现场问题都仍需实机证据才能定因。

```text
PIKOO_EXTENSIONS {"boot_id":17,"session_id":3,"wake_source":"K2","last_session_phase":"greeting","last_disconnect_reason":"greeting_timeout","greeting_requested":true,"greeting_audio_received":false}
PIKOO_SESSION {"boot":17,"session":3,"ms":82130,"event":"K2","value":140}
```

先采集会话记录，再静音做[记忆与存储卡诊断](usb.zh-CN.md)。静音会改变当前会话状态。

| 观察到的信号 | 如何排查 |
|---|---|
| `boot_id` 改变 | 查看 `reset_reason` 对应的 ESP-IDF 复位类型和 `boot_auto_allowed`。只有 `ESP_RST_POWERON` 可触发开机拨号。不能凭复位类型推断电池或开关故障。 |
| 同一 `boot_id` 下 `session_id` 增加 | 查看 `wake_source`。可能为 `power_on`、`keyword`、`K2`、`USB`、`photo_resume` 或 `file_read`。独立拍照确认识图可发起语音。通话中拍摄复用已有连接。 |
| `keyword` | 对照命中的三帧均分 `wake_score_at_trigger` 和触发音频块的归一化 `wake_audio_rms`。后者表示数字信号电平，不能代表室内声压。检查 `wake_errors`、`audio_rx_errors` 和附近的设备提示音。 |
| `K2` | 查看 `button_duration_ms` 和 `key_bus_error`。K1、K2 共用一次寄存器读取。读取失败或采样间隔超过 100 ms 后需先确认松键。 |
| 响过接通音 | 查看 `last_session_phase` 和 `last_disconnect_reason`。接通音只表明 Live 已报告启动。第一项结束原因保留到下次会话，清理动作不会覆盖它。 |
| 没有问候 | 先看 `wake_source`，独立拍照播报会跳过问候。普通通话中 `greeting_requested` 表示问候指令写入成功，`greeting_audio_received` 表示收到有效语音。接通音期间提前收到语音时不会重复请求，可能出现 false / true。 |
| 代理端仍有连接 | 分别看 `live_open` 和 `vision_stage`。圆板先停止真实麦克风上传并阻止继续发送。已连接的 WebSocket 最多等 400 毫秒正常关闭，随后中断阻塞的收发。网络仍可用时再给 TCP 留出 120 毫秒。[未完成的识图仍可使用 Wi-Fi](../firmware/platform/esp32/main/round_lifecycle.inc)。远端是否关闭要在代理端核对。 |
| 接入外设后 TLS 出错 | 对比建连时片内 DMA 可用字节数 `dma_free` 和最大连续块 `dma_largest`。同次启动中 `dma_alloc_failures` 增加表示有 DMA 分配失败，需结合组件日志和会话阶段定位。CONNECT 200 只说明代理接受了隧道请求。 |
| 任务或存储异常 | `session_progress` 表示会话循环近期有进展。`task_failures` 是[故障位图](../firmware/platform/esp32/main/task_health.hpp)。`memory_mode=session_only` 时参考[家庭数据恢复](context-memory.zh-CN.md)。 |

保持供电时用 `boot_id` 和 `session_id` 配对。重启后事件环清空。对于启动保护，普通 NVS 维护连续未稳定启动次数和每轮启动首次写入的异常摘要。`previous_boot_fault` 是最近一次保存的异常，可能早于上一次启动。连续三次启动都未达到 30 秒稳定运行条件后，下一次启动保护待机，K2 和唤醒词仍可用。计数器不能可靠写入时也不自动拨号。软件复位、看门狗和欠压默认待机。

## 从首个原因定位

| 信号 | 检查点 |
|---|---|
| `wifi_unavailable`、`wifi_lost`、`clock_timeout`、`connect_timeout` | 从拨号到 Live 确认启动共用 20 秒。核对 Wi-Fi、校时、代理、TLS 和 WebSocket 进度。 |
| `live_start_timeout`、`start_send_failed` | WebSocket 已连通。检查 `start_sent`（本地发送成功）、`first_live_message`（首个完整文本回包）和 `live_started`（有效启动确认）。前两项均不能单独证明 Live 已就绪。 |
| `dns_error`、`tcp_error`、`socket_error`、`proxy_error`、`tls_timeout` | 查看失败前的数值事件，区分域名解析、TCP、套接字等待、代理协商和 TLS 握手。代理返回 HTTP 200 仅说明隧道已建立。 |
| `authentication`、`rate_limit`、`tls_error`、`websocket_error`、`remote_close`、`live_protocol` | 分别排查认证、限流、TLS、传输、远端关闭和服务事件。`ws_close_code=0` 表示未取得关闭码。 |
| `cue_failed`、`cue_timeout`、`speaker_prepare`、`speaker_write` | 接通音有独立的 3 秒期限。核对 `audio_tx_errors`。已经听到部分声音仍可能在末尾失败。 |
| `greeting_enqueue_failed`、`greeting_send_failed` | 区分本地排队失败和实际发送失败。 |
| `greeting_timeout`、`greeting_drain_timeout`、`early_audio_full` | 首个有效音频限时 10 秒，从首个有效音频开始播放及排空再限 10 秒。提前到达的音频最多暂存约 2 秒。 |
| `microphone_start`、`microphone_read`、`queue_overflow`、`*_stall` | 查看采音错误、队列编号和对应任务。修复后通过下一次主动唤醒验证可恢复性。 |
| `standby`、`muted`、`K2_exit`、`K2_cancel` | 区分正常返回、静音、长按退出和连接中取消。问候尚无语音时短按 K2 会取消。 |

问候失败会保持停麦，关闭连接，尝试播放短促非人声失败音并显示琥珀色灯效，随后待机。扬声器故障时声音提示也可能不可用。不会自动重拨。相机关闭后无有效交流 20 秒且当前任务结束才道别，道别最多 10 秒。提示音结束有 500 ms 唤醒保护期。[时序](conversation-lifecycle.zh-CN.md)

## 可选硬件

`display_health` 和 `camera_health` 使用 `not_probed`、`ready`、`missing`、`fault`、`disabled`、`recovering`。对应的 `*_present` 只有在就绪或缺失时返回布尔值，其他状态为 null。相机任务存在不等于检测到了传感器，语音启动不会主动打开镜头。

SKU 30499 使用同模块 AXS5106L 的 I²C 应答辅助判断。复核还要求背光、传输、当前照片版本、完整渲染、至少 600 ms 展示和新实体确认。发送前重新检查模块。触控采样错误不能算松手。触控读数异常而模块仍应答时可用 K1。无法确认模块时停止照片发送。单向 SPI 无法检测所有黑屏、排线和背光故障，实际看不清照片时请取消。DMA 传输等待 120 ms，超时再等 250 ms，迟到完成后从整帧重画，否则隔离缓冲区并停刷，待下次启动重试。

## 实机记录

关闭其他串口程序。使用启用了全部插件的同一候选固件，并在每轮记录设备版本、供电和装壳情况。只在设备完全断电后更换屏幕或相机。先查清 USB 是否仍在供电。先在测试环境验证服务和提示音，不让设备自行制造测试语音。

```sh
python tools/stability.py watch --port PORT --setup both --seconds 259220 --out quiet.jsonl
python tools/stability.py audit quiet quiet.jsonl
python tools/stability.py watch --port PORT --setup both --seconds 120 --out wake-test.jsonl
python tools/stability.py audit wake-test wake-test.jsonl
python tools/stability.py watch --port PORT --setup both --seconds 10800 --out cycles.jsonl
python tools/stability.py audit cycles cycles.jsonl
python tools/stability.py watch --port PORT --setup both --seconds 3600 --out both.jsonl
python tools/stability.py audit matrix both.jsonl screen.jsonl camera.jsonl neither.jsonl
```

这些命令分场景使用。时长为示例，按实际进度调整。采集器每约 2 秒仅发送 `status`，只把允许字段写入新的私有文件。记录由操作员标注硬件组合。审计失败时查看 `errors`，缺测不能判通过。

1. **安静待机**　从未静音、持续本地推理的待机状态开始。设备与主机都需记录满 72 小时，唤醒命中、联网、回铃和上传计数不得增加。超过 10 秒的空白、重启和推理停滞都不通过。USB 会改变供电条件，还需在实际电池场景复查。
2. **本地命中隔离**　发送 `mute`，等到静音待机，再发送 `wake test on`、`unmute`。确认 `wake_test=true` 后开采集，等第一条记录后再喊唤醒词。至少一次命中，Wi-Fi、Live、回铃和上传均为零增量。测试模式 5 分钟自动到期，请提前完成并执行 `mute`、`wake test off`、`unmute`。
3. **连续会话**　在同一次启动内从待机开始，主动唤醒、等问候结束、完成对话并返回待机各 200 次。让采集器分别观察到聊天和待机。另由人核对延迟声音、串音和交互质量。
4. **硬件矩阵**　分别以 `both`、`screen`、`camera`、`neither` 标记双外设、仅屏、仅相机、均无。每组冷开机、K2、唤醒词各 10 次，采集从开机前开始，每次保持运行超过 30 秒。仅计入实际进入聊天、已收到问候且麦克风开始上传的唯一会话。相机可能仍未探测，需人工核实装配。无屏另试 K1，确认 `camera_confirmed_requests` 始终为零。
5. **独立故障实验**　在可控测试环境中让 Live 不返回问候、延迟首帧或断线，分别验证提示、真实 `uploaded_samples` 零增量和待机。单独验证音频输入输出故障、触控失效、无 SD、模型不可用时 K2 仍可用，以及连续短启动保护。家庭背景音与成人、儿童正常唤醒分开统计，只记录次数、时间和判定。人工检查复核画面和听感。

[主机测试](development.zh-CN.md)覆盖确定性模拟场景。实机通过还需要上述现场记录，真实服务连接可能产生费用。

### 验证圆板空闲道别

关闭相机，等最后一句播完。没有新发言或任务时，检查 `interaction` 是否在 20 秒后进入 `farewell`。输入待判定时最多再等 3 秒。确认 `uploaded_samples` 停止增长，听到一次 Live 道别，播放排空后 `live_open` 变为假。道别本身限时 10 秒。

启用且就绪时听辨“Hi, Pikoo”，确认扬声器播出的唤醒词没有触发重拨。禁用唤醒时检查是否省略提醒。另试播报道别时短按 K2 恢复对话，再长按 K2 直接挂断。

## 同板相机与语音验收

**虚拟时钟测试与实机测试分别记录。** 选用不含个人信息的测试材料。语音和确认识图可能计费，并向服务商传输音频或照片。采集器只发送 `status`。每组单独执行，先让设备进入对应的稳定状态，再启动日志，每次使用新文件。

```sh
python tools/stability.py watch --port PORT --setup both --seconds 1820 --out preview.jsonl
python tools/stability.py audit preview preview.jsonl
python tools/stability.py watch --port PORT --setup both --seconds 1820 --out review.jsonl
python tools/stability.py audit review review.jsonl
python tools/stability.py watch --port PORT --setup both --seconds 1800 --out camera-chat.jsonl
python tools/stability.py audit camera-chat camera-chat.jsonl
```

### 先判读采样结果

[采集器](../tools/stability.py)每两秒请求一次状态。检查 `passed` 和 `errors`。缺字段、间隔超过 10 秒、重启或任务失败都会使本组验收无效。排除原因后用新文件重新采集。

| 审计 | 日志需要证明什么 | 现场另看什么 |
|---|---|---|
| `preview` | 电脑和设备两边都达到 30 分钟，无线网络关闭，传屏帧数持续增长 | 画面连续变化，没有定格或唤醒 |
| `review` | 两边都达到 30 分钟，无线网络关闭，`confirmation_ready` 保持为真，拍摄数不变 | 屏幕一直显示同一张复核照片 |
| `camera-chat` | `camera_photos` 至少新增 100，同一通话持续有效，`uploaded_samples` 增长，连接、预连接和错误计数不变 | 双向听感和麦克风指示是否正常 |

### 用同一块板对比两个版本

1. 使用同一块板、相同光照、曝光和场景。在没有通话的条件下，分别计时从操作 K1 到看到首帧的耗时。固件提供 `camera_first_frame_ms` 时也一并记录。审计按 `camera_display_frames` 增量和设备经过的时间计算各段帧率，取中位数 `median_fps`。使用等长采样窗口，新版中位数至少达到基线的 90%。若旧版会自动关闭或缺少计数器，另取相同短时段独立计帧，注明方法。新版仍需完成两组各 30 分钟检查。两种本地模式都要求 Live 尝试、识图确认和音频上传样本为零增量。
2. 在同一通已建立的对话中用 K1 完成 100 次拍摄，每次之间重拍。采集期间保持通话。确认双向语音清楚、麦克风标志可见。工具检查采样间的上传进度、连接计数、队列异常和播放间断。另行关闭相机，保持安静，核对 20 秒空闲道别。
3. 用测试图片确认识图，等待期间询问无关问题。再从待机发起，分别覆盖 Live 先就绪和识图先返回。查看 `active_transports`、`vision_reuse`、`vision_preconnects`、`vision_result_ms`、`vision_audio_ms`。用 `session trace` 区分 `vision_accepted`、首个有效声音和 `vision_drained`。独立模式在排空前 `uploaded_samples` 不得增长。识图中长按 K2，检查只显示文字，不重新拨号。  让一段播报跨过提交后 15 秒，确认没有提前挂断，排空后再开麦。连续追问两次，核对回复和上传计数。挂断后在同一结果页用 K2 重开，检查只补发一次引用文字，确认次数不增加。
4. 连续取消和重拍 100 次，核对 `vision_cancelled`、`vision_stale` 并听辨是否混入旧答案。分别断开 Live、在正常通话中模拟识图失败，确认重试都要新手势。用 256 KiB JPEG 同时执行普通推理，记录 `internal_min`、`internal_largest`、`psram_peak`、`vision_stack_free` 和 `http_deferred`，对比旧版语音与识图时延。要求无复位、卡死和未经确认的上传。

通话内拍摄 100 次这组使用重拍即可完成，全程可以不发送照片。在线识图另做一组，事先确认发送次数，选取不含隐私的拍摄对象。**取消无法撤回已发送的数据。** [追踪交付事件](usb.zh-CN.md#相机与语音诊断) · [主机静默检查](development.zh-CN.md#相机和语音的静默回归)

定时采样无法证明实际播报内容，也可能漏掉两次采样间的短暂变化。请同时检查事件轨迹、屏幕和实际听感。[操作](camera.zh-CN.md) · [任务协作](architecture.zh-CN.md)
