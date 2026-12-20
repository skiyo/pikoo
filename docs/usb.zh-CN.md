# USB 命令参考

[English](usb.md) · **简体中文** · [文档目录](README.zh-CN.md) · [固件维护](firmware.zh-CN.md) · [数据去向](../SECURITY.zh-CN.md)

> **实验固件隐私提示**　使用 `--live-video` 构建的圆板长按 K1 会同时拨号和开启镜头。接通后会向 Live 发送画面，可能计费。待机长按 K3 打开相册。[查看视频版操作和验收限制](camera.zh-CN.md#live-12-传输实验)。以下常规操作适用于默认构建。

在仓库根目录执行，把 `PORT` 换成对应板型的数据端口。一个端口只交给一个监视器。已有项目监视器时命令会排队，需要在监视器里查看实际回执。发送成功无法证明命令已生效。

```sh
python -m serial.tools.list_ports
python tools/device.py diagnose --port PORT --command status
python tools/device.py diagnose --port PORT --command 'session trace'
```

把最多 511 个 UTF-8 字节的单行命令传给 `--command`，或在[原始串口](firmware.zh-CN.md)逐行输入。长传输使用专用工具。下方回执均为虚构节选。请保护日志、标识、标题和正文。

**静音维护**指先发送 `mute`，这会结束语音并清理工作上下文。等 `status` 显示 `muted=1`、`state=5` 和 `upload=0`。表中标明在线服务的操作会联网，其他操作在本地完成。未收到回执可能是设备正忙、插件禁用、未编入或状态不符。重试写入前先检查状态。

## 状态与语音

**语音连接和在线文本请求可能外发数据并产生费用。** 隔离实验请使用本地唤醒测试。`tone` 会发声，采样可能包含私人音频。

| 命令 | 板型和前提 | 影响、回执和判断 |
|---|---|---|
| `status` | 全部 | 读取 `diag: board=…` 和 `PIKOO_EXTENSIONS`，核对启动、触发源和首个错误。 |
| `session trace` | 全部，重点是圆板 | 读取本次启动最近 64 条事件，结合启动与会话 ID。 |
| `power status` | 圆板 | 本机状态、CPU MHz、USB 数据连接、锁引用和活动掩码 |
| `power stats` | 圆板 | 休眠次数、累计休眠与清醒毫秒数、恢复错误 |
| `agent capabilities` · `agent state` | 全部，静音维护 | 查看 `PIKOO_DEVICE`，比较已声明动作与当前就绪状态。 |
| `mute` · `unmute` | 全部可静音，已配置语音板可解除 | 停采或恢复本地收听。操作后核实 `muted`。 |
| `wake` · `stop` · `end` | 语音板 | 请求 Live 连接、打断当前输出或结束并清空上下文。检查 `state` 和 `upload`。 |
| `wake test on` · `wake test off` | 已启用唤醒，静音维护，网络空闲 | 先开启再解除静音，确认 `wake_test=1`。按[测试步骤](stability.zh-CN.md)在五分钟到期前退出。 |
| `wake trace` · `wake capture` | 未静音待机，唤醒已启用 | 敏感的检测器诊断，私下使用[唤醒测试工具](../models/hi-pikoo/README.zh-CN.md)。 |
| `agent ask TEXT` | 全部，静音维护，编入 Wi-Fi 且配置 LLM | 在线请求，可能调用已授权的工具并写入。等 `PIKOO_AGENT_REPLY`。USB 文本不会自动保存作品。 |

```text
diag: board=waveshare-audio-v1.1 ... state=5 ... muted=1 upload=0
PIKOO_SESSION {"boot":17,"session":3,"ms":82130,"event":"K1_hold","value":1000}
```

## 相机与语音诊断

查看 `screen_dim` 判断屏幕是否变暗。`photo_storage` 和 `photo_memory` 分别表示原图存卡和 SQLite 记忆回执。0 表示未执行，1 处理中，2 提交成功，3 失败。变暗时先唤亮，等满 600 毫秒再重新确认。

在编入相机的圆板上，比较同一 `boot_id` 下两次 `status`，并在 64 条事件被覆盖前查看 `session trace`。以下是**虚构的节选**，省略了其他字段。第一行表示通话中正在复核，其余行展示本机确认后可能收到的记录。点复核页对勾时，`vision_confirm` 之前会出现 `touch_confirm`。短按 K3 时对应事件为 `K3_short`。

```text
PIKOO_EXTENSIONS {"boot_id":17,"session_id":3,"photo_stage":"review","confirmation_ready":true,"interaction":"chat","live_open":true,"uploading":true,"vision_stage":"idle"}
PIKOO_SESSION {"boot":17,"session":3,"ms":94000,"event":"vision_confirm","value":12}
PIKOO_SESSION {"boot":17,"session":3,"ms":94010,"event":"vision_queued","value":12}
PIKOO_SESSION {"boot":17,"session":3,"ms":94022,"event":"vision_queue_ms","value":12}
PIKOO_SESSION {"boot":17,"session":3,"ms":95110,"event":"vision_uploaded","value":0}
PIKOO_SESSION {"boot":17,"session":3,"ms":97300,"event":"vision_result_ms","value":3300}
PIKOO_SESSION {"boot":17,"session":3,"ms":98200,"event":"vision_offered","value":12}
PIKOO_SESSION {"boot":17,"session":3,"ms":98300,"event":"vision_accepted","value":12}
PIKOO_SESSION {"boot":17,"session":3,"ms":99500,"event":"vision_audio_ms","value":5500}
PIKOO_SESSION {"boot":17,"session":3,"ms":102700,"event":"vision_drained","value":3200}
```

只看 `vision_accepted` 无法确认播完。`vision_drained` 的值为首次确认有效声音到排空的毫秒数，独立识图后应紧接着进入 `chat`。在同一结果页主动重新通话时，`vision_context_sent` 表示文字已入发送队列，`vision_context_failed` 表示未入队。两者都不代表服务端已收到内容。

| 想确认什么 | 对照字段 | 如何判断 |
|---|---|---|
| 屏幕停在哪一步 | `photo_stage`、`camera_preview`、`confirmation_ready` | 依次可能是 `idle`、`preview`、`capturing`、`review`、`sending`、`answer`。取景要有新帧。等满 600 毫秒仍需人确认。 |
| 真实声音是否上传 | `interaction`、`microphone_mode`、`uploading`、`uploaded_samples`、`photo_silence_frames` | 看采样数增量。`preparing` 阶段 Live 已连接，也可能只在传合成静音。 |
| 拍照是否触发建连 | `session_id`、`live_attempts`、`vision_reuse`、`vision_preconnects` | 复用计数表示已连接聊天中确认识图的次数。预连接计数表示拍照触发的建连尝试。即使从待机进入，来源也标记为 `photo_resume`。 |
| 请求有没有推进 | `vision_worker`、`vision_stage`、`camera_confirmed_requests`、`camera_http_status` | 任务标志表示创建成功。确认计数在上传前增加。状态码 0 表示尚未记录 HTTP 状态。 |
| 多久开始播报 | `vision_result_ms`、`vision_audio_ms` | 均从确认开始。前者计到视觉任务完成，后者计到观察到首次有效语音写入。0 可能表示尚在等待。接收回执不能证明已经出声。 |
| 为什么慢 | `active_transports`、`http_deferred`、`internal_min`、`internal_largest`、`psram_peak`、`vision_stack_free` | 统计已建立的 Live 连接和正在交换数据的 HTTP 连接，排除空闲 HTTP 客户端。延后次数反映资源压力。堆和栈以字节计。 |
| 为什么还没道别 | `live_quiet_ms`、`live_idle_blockers` | 前者是空闲毫秒数。后者按位表示说话（1）、任务（2）、输入收尾（4）或识图（8）。输入收尾只额外宽限 3 秒。`idle_farewell` 记录发起道别时的空闲时长。 |
| 音画是否卡顿 | `camera_first_frame_ms`、`camera_preview_fps`、`camera_display_frames`、`playback_gaps`、`playback_gap_max_us`、`audio_queue_errors` | 比较实际传屏帧数和间断计数的变化。最大间断时长以微秒计。 |
| 旧结果有没有被拦截 | `vision_cancelled`、`vision_stale` | 取消时可能还没有回包，两项计数不必相等。 |

`vision_stage` 按 `waiting_network` → `queued` → `encoding` → `uploading` → `waiting_result` 推进，结束时为 `completed`、`failed` 或 `cancelled`。`idle` 表示当前没有任务。编码与上传交错进行，这些状态没有各自独立的时限。轮询也可能漏掉短暂变化。

独立拍照时，确认可能早于新的 Live 会话编号。请在同一次启动内，按 `vision_confirm`、`vision_queued`、`vision_offered`、`vision_accepted` 的请求编号串联事件。`vision_queue_ms` 是等待 HTTP 资源的毫秒数。`vision_uploading` 表示开始写请求，上传时 `status` 的 `vision_upload_percent` 只计算本机已写出的正文比例。`vision_uploaded` 表示本机已写完请求，服务端仍可能拒绝。其他视觉 `_ms` 事件记录从确认开始的耗时。[排查结果缺失](troubleshooting.zh-CN.md#照片和语音分别排查) · [采样验收](stability.zh-CN.md#同板相机与语音验收)

## 只读性能计数器

三块板均可本地执行以下命令，不主动联网，不写入存储。每次返回一行 `PIKOO_RUNTIME` JSON。缺少字段或 `available=0` 表示探针不可用。没有样本时先核对固件和监视器。

| USB | 适用范围 | 观察项目 |
|---|---|---|
| `perf status` | 全部 | 会话处理、按键派发、本地停止的 P99 微秒数，资源占用位图与延迟次数。圆板的 `key_bus_reads`、`key_bus_errors` 和 `key_bus_max_us` 分别为开机以来的按键读取次数、失败次数和最长读取耗时（微秒）。`touch_deferred` 记录切换麦克风时暂缓的触控采样次数，`touch_bus_errors` 记录实际触控读取失败次数。 |
| `heap status` | 全部 | 内部 RAM、DMA 和外部可用字节，最大连续块、分配失败与历史低水位。 |
| `tasks status` | 全部 | 两次采样间的任务运行计数差、栈最小余量。判断卡死前先看是否主动休眠。 |
| `audio stats` | 有音频链路 | 缓冲毫秒数、上传帧、解码、供给间隙、本地播放间隙、队列及 I²S 错误。问候或照片讲解排空后重新缓冲的次数记在 `narration_refills`，最近一次间隔记在 `narration_refill_us`，与播放中断分开统计。软件间隙不能单独证明 DMA 欠载。 |
| `network stats` | 已启用的客户端 | 最近一次观察到的 DNS、TCP、代理 TLS、CONNECT、服务 TLS、发送、首字节和解析耗时，单位微秒。复用连接时会跳过部分阶段。漫游后核对 `wifi_order_pending` 和 `wifi_save_failures`。 |
| `storage stats` | 全部 | 请求和照片积压、草稿标记、读写最大耗时（微秒）与错误。导出前等提交完成。 |
| `camera stats` | 圆板摄像头 | 首帧毫秒数、帧率乘 10、丢帧、识图及播报毫秒数。以微秒记录等帧 `frame_wait_us`、转换或解码 `decode_us`、渲染 `render_us`、含渲染的绘制总耗时 `transfer_us`，以及摄像头 DMA 时间戳到绘制完成的间隔 `sensor_to_lcd_us`。在同一时间段内对比采集帧数 `preview_frames` 和显示帧数 `display_frames` 的增量。 |

采样包含 USB 开销。P99 各取最近最多 128 个样本。按键计时截止到派发或本地停止处理。实际亮屏反馈和扬声器静音需要另行测量。

圆板通话期间，在打开取景前后各读一次 `perf status`。`i2c_wait_timeouts` 统计等待共享总线时已耗尽预算的请求，`i2c_driver_timeouts` 统计取得总线后驱动返回的超时。两项都包含共享这条总线的所有外设。按键和触控故障分别查看 `key_bus_errors` 和 `touch_bus_errors`。手势中断后需要松开重按。

- 触控选寄存器和读取共用一次总线占用，保留中间的 STOP。总线忙时跳过采样并取消当前手势。`touch_bus_busy` 统计因总线忙跳过的次数，包含在 `touch_deferred` 内，后者还计入编解码器占用。`touch_reads` 记录实际读取次数，`touch_max_us` 记录耗时峰值。排查时核对 `touch_last_code`、`touch_last_phase`（1 为选寄存器，2 为读取）和 `touch_deadlines`（选寄存器耗尽整次预算）。
- `heap status` 中的 `last_failure_bytes` 和 `last_failure_caps` 记录最近一次失败申请的字节数与 ESP-IDF 内存能力掩码。在同一次启动内比较 `allocation_failures` 和 `dma_failures` 的增量。单次申请失败后仍可能通过备用路径完成操作。
- `camera stats` 中的 `last_width` 表示最近一帧通过检查的宽度（224 或 320）。`open_errors`、`native_retries`、`fallback_opens` 和 `resets` 分别统计打开失败、原生尺寸重试、成功打开回退模式、坏帧或超时导致的重启次数。恢复后仍可查看 `last_open_error` 和 `fallback_reason`。
- 在同一次启动内比较计数增量。`rejected` 按第一处失败将 `drops` 拆分。`frame_timeout` 表示驱动未返回帧，`jpeg_invalid` 表示输入格式或源尺寸不符，`jpeg_short_input` 表示解码时输入不足。其余项分别记录像素内存、解码器初始化、头部解析、尺寸校验、解码和输出长度问题。稳定取景期间用 `display_frames` 增量除以经过秒数，得到实际送屏帧率。新画面到达时，屏幕可能跳过旧的已解码画面。最近一次取景设置的 `preview_ring_bytes` 为 8192 表示使用片内中转，为 0 表示直接 DMA 或尚未打开过取景。`dma_waits` 记录因片内空间不足而等待的打开次数，`direct_opens` 和 `direct_drops` 分别统计直收取景成功打开次数和该路径的坏帧数。

## 记忆和文件

**更改记录前先备份。** USB 删除会直接作用于传入的 ID。本地维护有直接操作权限，语音确认规则无法保护开放的串口。持卡人可以读取卡片。

| 命令 | 板型和前提 | 影响、回执和判断 |
|---|---|---|
| `memory status` · `memory check` · `memory check --deep` | 全部，静音维护 | 状态命令查看计数。两种检查命令都按备份规则检查 SQLite 与应用记录。遇到 `storage_failed` 保留原镜像。 |
| `memory list 0` · `memory tasks 0` · `memory episodes 0` | 全部，静音维护 | 分别读取显式记录、精简进度索引或完整经历。偏移 0、5、10… 每次最多五条。 |
| `memory search TERM` | 全部，静音维护 | 检索显式记忆与经历，检查 `entries`、`episodes` 和 ID。 |
| `memory auto on` · `memory auto off` | 全部，静音维护 | 持久修改自动整理开关，检查 `auto`。已有记录保留。启用后符合条件的对话可能额外调用 LLM。 |
| `memory forget ID` | 全部，静音维护 | 删除已核对的记录及其关联固定项。检查 `saved` 后再检索。 |
| `agent memory JSON` | 全部，静音维护 | 调用[本地记忆工具](usage.zh-CN.md)，是否写入取决于具体动作。检查 `PIKOO_AGENT_MEMORY`。 |
| `files status` | 编入 SD 的圆板 | 查看挂载、授权、容量和最近操作。仅 `mounted` 无法证明保存成功。 |
| `files inspect` | 已授权当前卡，静音待机 | 只读枚举。`temporary` 为暂存文件数，`without_signature` 为未找到对应签名文件的原图或文档数。 |
| `files finish ID` | 同上。先备份卡，这会写入卡 | 仅补完指定编号的本机已签名暂存内容，拒绝覆盖。核对 `ok` 和相册。操作中断时先重新检查卡。 |
| `files enable` · `files off` | 圆板，静音维护 | 持久授权或撤销，先检查 `ok`，再看 `ready`。保留原有文件。 |
| `files list 0` · `files list photos 0` | 圆板，静音维护，已授权卡 | 按偏移查看作品或照片索引。遇到 `unavailable` 检查[卡状态](files.zh-CN.md)。 |

按 `memory status`、`memory check`、`files status` 顺序摘录，检查通过也无法证明每段经历都能按预期召回。

```text
PIKOO_AGENT_MEMORY {"backend":"sqlite","ok":true,"bytes":86016,"capacity":1572864,"explicit":2,"episodes":1,"auto":true,"busy":false,"requests":0,"summary_errors":0,"save_errors":0}
PIKOO_AGENT_MEMORY {"backend":"sqlite","ok":true}
PIKOO_FILES {"mounted":1,"ready":1,"allowed":1,"bytes":8000000000,"free":7000000000,"error":0,"operation":"none"}
```

## 本机设置与测试

**音量、方向和插件覆盖可能跨重启保留。** 先记下原值，核对当前构建支持的能力。这些控制无需服务商。

| 命令 | 适用条件 | 如何验证 |
|---|---|---|
| `extension ID on` · `extension ID off` · `extension ID default` | 全部，静音维护，仅限已编入且可切换的插件 | 读 `PIKOO_EXTENSIONS`。default 移除覆盖，实际可用性还取决于硬件和依赖。 |
| `volume -24` · `volume low` · `volume normal` · `volume higher` · `volume louder` · `volume full` | 语音板，已启用音量控制，数字范围 −50…0 dB | 从低音量开始。核对实际 `gain_db`、`at_limit` 和 `saved`。 |
| `tx hold` | 语音板上传期间，仅限故障测试 | 当前连接继续计费。暂停发送任务 1500 ms，可能导致掉音。核对 `tx_holds`。 |
| `tone` | 音频就绪的空闲语音板，间隔超过 5 秒 | 本地发声，无声时检查扬声器状态。 |
| `rotate 90` · `rotate 270` · `rotate 0` · `rotate 180` | 两种屏幕均支持 90/270，仅圆板支持 0/180 | 重启后核对方向和触控映射。 |
| `button check` · `button check off` | 圆板待机 | 临时按键测试。检查 `PIKOO_BUTTON check=armed duration_ms=15000`。 |
| `display sample` · `display review` · `touch check` | 圆板对应模块就绪 | 检查画面和 `PIKOO_TOUCH` 坐标，测试不能授权发送照片。 |
| `touch trace` · `touch stop` | 圆板触控 | 30 秒内输出原始坐标、映射坐标和方向。停止可提前结束。 |
| `touch calibrate` | 圆板静音待机，关闭相机和通话 | 一分钟内依次轻点五个亮点。仅报告 `flip_mask`，0 正常、1 左右、2 上下、3 两者、-1 不匹配。不写设置，不联网，不拍摄。 |
| `rgb status` · `rgb test colors` · `rgb test off` | 圆板，空闲时测试 | 查看 `PIKOO_RGB` 和灯环。[其他灯效](audio-board.zh-CN.md)。 |
| `eyes freeze` · `eyes resume` | 双眼板 | 观察眼睛动画暂停和恢复。 |

结构化动作使用 [body.py](usage.zh-CN.md) 和[工具参考](family-tools.zh-CN.md)。串口命令不能替代照片上传、作品朗读或文件删除的实体确认。

## 三块板通用的电脑维护工具

**先核对目标板、导出和私有备份。** 安装或恢复可能覆盖数据，重启后网络配置可能重新生效。关闭串口监视器。以下大写参数为占位符。固件预检在电脑本地执行。家庭传输工具自动请求静音维护，没有预检开关。

[device.py](../tools/device.py) · `python tools/device.py ACTION --port PORT`

| ACTION 与参数 | 影响和核对方式 |
|---|---|
| `backup --backup NEW_DIR` | 读取并验证整片 Flash，镜像与清单一同保密。 |
| `install --board BOARD --build DIR --backup VERIFIED_DIR` | 首装写启动器、分区表和应用，核对已验证的设备。`--config` 要求见[首装](getting-started.zh-CN.md)。 |
| `upgrade --board BOARD --build DIR` | 仅限同布局。重启核对版本和存储。 |
| `migrate-layout --board BOARD --build DIR --backup NEW_DIR --dry-run` | 仅检查本地构建。写入前须满足[迁移条件](storage.zh-CN.md)。 |
| `configure --agent-file MARKDOWN` | 已配置的设备只修改非空 Agent 字段，然后重启。先用 `--dry-run` 离线校验。需要支持[独立导入](configuration.zh-CN.md)的固件。 |
| `configure --config JSON --agent-file MARKDOWN` | 替换服务配置并重启。Markdown 参数可选。检查服务就绪状态，避免输出凭证。 |
| `restore --backup VERIFIED_DIR` | 覆盖同一设备的全部 16 MiB。可能丢失之后的数据并恢复旧记录。核对镜像验证结果。 |
| `diagnose --command LINE` | 影响取决于传入命令。先查 `status`。 |

[local-agent-usb.py](../tools/local-agent-usb.py) · `python tools/local-agent-usb.py --port PORT OPERATION`

| OPERATION 与参数 | 影响和核对方式 |
|---|---|
| `export NEW_FILE` · `export NEW_FILE --legacy` | 写入私有原生备份或兼容 v2 导出。使用新路径。无法兼容时保留原生副本。 |
| `restore FILE` | 校验原生备份，替换可用数据库并重启。核对条数与 `memory check`。 |
| `import FILE` · `recover FILE` | 用旧 v2 数据替换可用数据库并重启。无法修复挂载失败的库。若拒绝，保留设备镜像。 |
| `provision --config JSON` · `forget` | 替换或删除服务配置，保留家庭记录。核对接受结果并重启生效。 |
| `reboot` | 丢弃临时上下文。重启后重新检查端口。 |

[配置](configuration.zh-CN.md) · [备份格式](storage.zh-CN.md) · [故障排查](troubleshooting.zh-CN.md)

## 读取功耗诊断

两条只读命令都返回 `PIKOO_POWER`。先检查 `pm`、`meter` 再使用计数。`locks` 表示 Pikoo 申请的性能锁引用数，每份同时锁定最高频率和禁止自动休眠。`blockers` 是下列活动位之和。即使为零，USB 数据连接（`usb_host=1`）和驱动锁也可能阻止自动休眠。`cpu_mhz` 是执行 USB 命令时的瞬时读数，电流需要外部仪表。

| 位值 | 含义 |
|---|---|
| 1、2、4、8 | Live、相机、识图、作品库 |
| 16、32、64、128 | 网络、音频、本地唤醒、显示 |
| 256、512、1024 | SD 操作、SQLite 操作、后台推理 |
| 2048、4096、8192 | USB 维护、启动、传感器 |

用 `button check` 屏蔽按键动作 15 秒，1 表示按下。检查 K1.hold、K2.hold 或 K3.short，结束后松开全部按键。`session trace` 也会保留消抖后的 `K1_down`、`K1_up` 等事件。松键时的 `value` 是按下毫秒数。K1、K2 短按只记事件。用 `status` 核对 `audio_powered`、`key_guard`、`wake_listening`、`sd_retries` 和 `sd_generation`。[验收步骤](stability.zh-CN.md)

圆板 `status` 中的 `wifi_saved` 是保存的网络数量，`wifi_setup` 表示正在[手机配网](configuration.zh-CN.md#wifi-setup)，`wifi_radio` 表示无线电是否开启。`button check` 中的 `K1K2.hold` 只验证手势，不开热点。配网时 USB 仅接受状态查询。

### 复核圆板背光

正常待机时，先关闭取景和作品库，等临时提示结束，再读 `status`。`screen_sleep=true` 表示面板休眠命令已发出且驱动未报告错误。`display_visible=false` 表示软件没有点亮画面。还要检查 `backlight_held_low=true`、`backlight_signal_high=false` 和 `backlight_errors=0`。前两项表示已锁定低电平且读取时未发现高脉冲，后一项是本次启动以来的背光操作错误数。

从待机发送 `display sample` 或 `display review`，本地样图显示约 15 秒，随后自动熄屏。此时不启动相机、识图或语音。显示样图时应能测到高脉冲，熄屏后再核对上述三项。USB 只在查询时取样。电池待机时是否透光要在暗处复核，不能从引脚读数推算整机电流。
