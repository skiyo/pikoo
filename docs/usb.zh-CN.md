# USB 命令参考

[English](usb.md) · **简体中文** · [文档目录](README.zh-CN.md) · [固件维护](firmware.zh-CN.md) · [数据去向](../SECURITY.zh-CN.md)

> **摄像头与麦克风**　先对准适合分享的物品，再长按 K1 一秒。标准圆板通话时会向 Live 发送语音和抽样画面，可能产生费用。再次长按 K1 结束通话并关镜。启用并授权存卡后，短按 K2 可在本地留一张照片。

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
| `wake` · `stop` · `end` | 语音板 | 圆板要求实体 K1，拒绝 USB 唤醒拨号。双眼板 wake 可拨号。stop 打断，end 结束会话。 |
| `wake test on` · `wake test off` | 已启用唤醒，静音维护，网络空闲 | 先开启再解除静音，确认 `wake_test=1`。按[测试步骤](stability.zh-CN.md)在五分钟到期前退出。 |
| `wake trace` · `wake capture` | 未静音待机，唤醒已启用 | 敏感的检测器诊断，私下使用[唤醒测试工具](../models/hi-pikoo/README.zh-CN.md)。 |
| `agent ask TEXT` | 全部，静音维护，编入 Wi-Fi 且配置 LLM | 在线请求，可能调用已授权的工具并写入。等 `PIKOO_AGENT_REPLY`。USB 文本不会自动保存作品。 |

```text
diag: board=waveshare-audio-v1.1 ... state=5 ... muted=1 upload=0
PIKOO_SESSION {"boot":17,"session":3,"ms":82130,"event":"K1.hold","value":1000}
```

## 相机与语音诊断

在同一通话中对比两次 `status`。用 `session trace` 看首个故障和镜头事件。以下是合成片段。

```text
PIKOO_EXTENSIONS {"profile":"pikoo-k1-live-v2","boot_id":17,"session_id":3,"wake_source":"K1","interaction":"chat","uploading":true,"rtc":true,"rtc_permitted":true,"rtc_sharing":true,"rtc_frames":12}
PIKOO_SESSION {"boot":17,"session":3,"ms":94000,"event":"rtc_first_frame","value":5}
```

用 `camera stats` 对照 `preview_width`、`preview_height`、`display_frames`、`display_gap_p95_us`（最近 128 个间隔）和当前或上轮取景的 `display_gap_max_us`。`snapshot_frame` 是按下时暂留的本机帧标识。`snapshot_queued` 只表示请求入队，`snapshot_saved` 表示文件确认成功，`photo_links_saved` 单独统计经历关联。卡片故障后比对 `snapshot_failed`、`snapshot_uncertain`、`snapshot_reverified`、`snapshot_error`、`snapshot_write_ms`、`photo_links_waiting`、`photo_links_skipped`。重新核验不重发写入或补建关联。

事件值是本机取景代次，与持久化照片编号无关。纯语音构建报告 `pikoo-k1-voice-v2`，不包含媒体连接计数。

| 想确认什么 | 对照字段 | 如何判断 |
|---|---|---|
| 仅在本机取景吗 | `camera_preview`、`camera_display_frames`、`display_visible` | 看增量。显示不等于共享。 |
| 真实声音在发送吗 | `microphone_mode`、`uploading`、`uploaded_samples`、`rtc_mic`、`rtc_silence` | 区分采集包与合成静音包。`rtc_tx`、`rtc_mic` 和 `rtc_silence` 按 40 毫秒批次计数，每批含两个 20 毫秒 RTP 包。 |
| 句首从哪一步丢失 | `audio stats` 中的 `rx_overruns`、`mic_starvations` | 对比前后增量。前者是 I²S 接收队列溢出，后者是发送启动后没有待发采音块的次数。开场保护期间主动等待不算缺音。 |
| 对端收到了多少音频 | `network stats` 中的 `rtc_audio_reports`、`rtc_audio_loss`、`rtc_audio_peak_loss`、`rtc_audio_peak_behind`、`rtc_audio_peak_jitter_ms` | 依次是本次 WebRTC 通话收到的音频报告数、对端累计丢包的最新值和峰值、发送与反馈序号的最大差距（包）、峰值抖动（毫秒）。没有报告时无法判断送达情况。 |
| 开启功放是否重试 | `audio stats` 中的 `amplifier_retries` | 视频版在开启功放时若遇总线超时，仅在仍输出静音、播放未取消时重试。首次尝试后的 40 毫秒内最多发起两次重试。结合 `i2s_errors` 和 `i2c_wait_timeouts` 判断是否恢复。 |
| 设备发出了什么 | `rtc_video_packets`、`rtc_video_markers`、`rtc_video_multi`、`rtc_video_fragmented`、`rtc_video_fu_parts`、`rtc_video_largest`、`rtc_video_over`、`rtc_video_gaps`、`rtc_video_repeated` | RTP 包数、帧末标记数、多包帧数、使用 FU-A 分片的帧数、分片包数、最大包字节数、超过 1,300 字节的包数、发送序号缺口和重复或倒序包数。一帧多包也可能只是多个独立 NAL 单元。 |
| Live 反馈如何 | `rtc_video_reports`、`rtc_video_loss`、`rtc_video_peak_loss`、`rtc_video_covered` | 接收报告数、最新累计丢包、累计丢包峰值、报告范围内的帧末标记数。无报告时送达情况未知。 |
| 本机为何舍弃采样帧 | `rtc_video_expired`、`rtc_video_cancelled` | 画面过期、授权撤销或镜头代次变化导致的取消。均是开机以来的本机累计计数。 |
| 开场插话积压了多久 | `rtc_opening_pending_ms`、`rtc_opening_peak_ms` | 仅统计这次 WebRTC 开场暂存的麦克风音频时长和峰值。恢复实时传输或挂断后，当前值应归零。网络传输和模型处理另计。 |
| 本轮画面是否提交 | `rtc_permitted`、`rtc_sharing`、`rtc_frames` | 分别表示授权、首帧提交和计数。没有模型理解回执。 |
| 通话是否空闲 | `live_quiet_ms`、`live_idle_blockers` | 位 1、2、4 对应可听回答、任务和近期输入。 |
| 是否尝试招呼 | `greeting_requested`、`greeting_audio_received`、`rtc_optional_errors` | 可选招呼、开场音频和可选控制消息发送失败，仅为本机观测。 |
| 是否卡顿 | `rtc_max_gap_ms`、`rtc_drop`、`camera_preview_fps`、`audio_queue_errors`、`playback_gaps` | 分别对照本地播放、显示和传输。 |
| 视频发得慢还是失败 | `rtc_video_slow`、`rtc_video_peak_ms`、`rtc_video_expired`、`rtc_video_errors`、`rtc_video_fault` | 本次启动以来，成功提交耗时超过 40 毫秒的次数、成功提交耗时峰值、过期帧数、视频链路故障次数和最近故障码。按通话前后差值看计数。 |
| 画面是否及时 | `rtc_frame_peak_ms`、`rtc_frame_late`、`rtc_stale_runs` | 已提交帧的最大帧龄、已提交但帧龄达到 750 毫秒的帧数、连续至少三帧过期的段数。按通话前后差值看计数。 |
| 为何跳过问候 | `session trace` 中的 `opening_skipped` | 1 检测到人声，2 已有输入，3 任务中，4 通话不可用，5 已有回答，6 持续忙，7 超时，8 入队失败。 |
| 是否收到关闭回执 | `rtc_started`、`rtc_closed` | 没有回执时远端状态无法确认。 |

请结合[实机证据](stability.zh-CN.md)判断实际质量。

## 只读性能计数器

三块板均可本地执行以下命令，不主动联网，不写入存储。每次返回一行 `PIKOO_RUNTIME` JSON。缺少字段或 `available=0` 表示探针不可用。没有样本时先核对固件和监视器。

| USB | 适用范围 | 观察项目 |
|---|---|---|
| `perf status` | 全部 | 会话处理、按键派发、本地停止的 P99 微秒数，资源占用位图与延迟次数。圆板的 `key_bus_reads`、`key_bus_errors` 和 `key_bus_max_us` 分别为开机以来的按键读取次数、失败次数和最长读取耗时（微秒）。`touch_deferred` 记录切换麦克风时暂缓的触控采样次数，`touch_bus_errors` 记录实际触控读取失败次数。 |
| `heap status` | 全部 | 内部 RAM、DMA 和外部可用字节，最大连续块、分配失败与历史低水位。 |
| `tasks status` | 全部 | 两次采样间的任务运行计数差、栈最小余量。判断卡死前先看是否主动休眠。 |
| `audio stats` | 音频链路 | 缓冲毫秒数、上行帧、解码、播放间隔、队列和 I²S 错误。对比同一通话内的增量。 |
| `network stats` | 已启用的客户端 | 最近一次观察到的 DNS、TCP、代理 TLS、CONNECT、服务 TLS、发送、首字节和解析耗时，单位微秒。复用连接时会跳过部分阶段。漫游后核对 `wifi_order_pending` 和 `wifi_save_failures`。 |
| `storage stats` | 全部 | 待处理请求、自动草稿、读写耗时最大值（微秒）与错误。提交完成后再导出。 |
| `camera stats` | 圆板摄像头 | 首帧毫秒数、帧率乘 10、丢帧。分别查看 `frame_wait_us`、`decode_us`、`render_us` 和 DMA 耗时。 |

采样包含 USB 开销。P99 各取最近最多 128 个样本。按键计时截止到派发或本地停止处理。实际亮屏反馈和扬声器静音需要另行测量。

`network stats` 中，`live` 记录媒体隧道或 WebSocket，`ticket` 记录 Live 建会请求，`search` 记录网页搜索与提取，`backend` 记录推理和记忆整理。建会与搜索两组数据在首次使用后出现。各 HTTP 组的 `stage`、`elapsed_ms`、`http_status` 和分段耗时来自最近一次尝试。状态码 0 表示没有得到完整的 HTTP 响应。请对比两次采样中 `attempts`、`retries` 和 `errors` 的增量。这些计数会累积，成功后仍可看到之前的 `last_fault` 与 `fault_code`。

Live 建会与搜索在**首次写入 POST 之前**遇到临时连接故障，若还剩超过 4 秒，可在原时限内补试一次。开始写入后、收到 HTTP 错误、用户取消或证书校验失败时均不会补试。已接通的会话断开后不会自动重拨。

圆板通话期间，在打开取景前后各读一次 `perf status`。`i2c_wait_timeouts` 统计等待共享总线时已耗尽预算的请求，`i2c_driver_timeouts` 统计取得总线后驱动返回的超时。两项都包含共享这条总线的所有外设。按键和触控故障分别查看 `key_bus_errors` 和 `touch_bus_errors`。手势中断后需要松开重按。

- 触控选寄存器和读取共用一次总线占用，保留中间的 STOP。总线忙时跳过采样并取消当前手势。`touch_bus_busy` 统计因总线忙跳过的次数，包含在 `touch_deferred` 内，后者还计入编解码器占用。`touch_reads` 记录实际读取次数，`touch_max_us` 记录耗时峰值。排查时核对 `touch_last_code`、`touch_last_phase`（1 为选寄存器，2 为读取）和 `touch_deadlines`（选寄存器耗尽整次预算）。
- `audio stats` 中的 `pcm_pool_bytes` 表示播放池持有的可复用 PCM 页总字节数。结合 `buffer_ms` 查看实际待播时长。播放锁忙时会省略字节数，可稍后再查。
- `heap status` 中的 `last_failure_bytes` 和 `last_failure_caps` 记录最近一次失败申请的字节数与 ESP-IDF 内存能力掩码。在同一次启动内比较 `allocation_failures` 和 `dma_failures` 的增量。单次申请失败后仍可能通过备用路径完成操作。
- `camera stats` 中的 `last_width` 表示最近一帧通过检查的宽度（224 或 320）。`open_errors`、`native_retries`、`fallback_opens` 和 `resets` 分别统计打开失败、原生尺寸重试、成功打开回退模式、坏帧或超时导致的重启次数。恢复后仍可查看 `last_open_error` 和 `fallback_reason`。
- 在同一次启动内比较计数增量。`rejected` 按第一处失败将 `drops` 拆分。`frame_timeout` 表示驱动未返回帧，`jpeg_invalid` 表示输入格式或源尺寸不符，`jpeg_short_input` 表示解码时输入不足。其余项分别记录像素内存、解码器初始化、头部解析、尺寸校验、解码和输出长度问题。稳定取景期间用 `display_frames` 增量除以经过秒数，得到实际送屏帧率。新画面到达时，屏幕可能跳过旧的已解码画面。最近一次取景设置的 `preview_ring_bytes` 为 8192 表示使用片内中转，为 0 表示直接 DMA 或尚未打开过取景。`dma_waits` 记录因片内空间不足而等待的打开次数，`direct_opens` 和 `direct_drops` 分别统计直收取景成功打开次数和该路径的坏帧数。

<a id="live-receipts"></a>

## 读懂 Live 时延与用量

圆板视频版可在通话中及连接关闭后各读一次 `network stats`。查询本身不访问服务商，只返回数值，不含对话。下表中除取样耗时外，时间单位均为毫秒。

| 阶段 | 字段 | 怎样理解 |
| --- | --- | --- |
| 建连 | `rtc_ticket_ms`、`rtc_ready_ms` | 从发起媒体请求到收到 HTTP 响应、到媒体和控制通道全部可用的累计时间。包含请求内部的 Wi-Fi 和校时等待。 |
| 握手 | `rtc_handshake_ms` | 从应用 SDP 应答到媒体和控制通道可用。USB 日志中的 `ice_ms` 现在只计这段，`media_ms` 则覆盖到连接收尾。 |
| 接收音频 | `rtc_first_audio_ms`、`rtc_first_voice_ms` | 从同一请求到首个有效音频包、首个超过电平阈值的信号。音频可以早于控制通道到达。这些时间只代表收到数据，零表示还没观测到。 |
| 收尾 | `rtc_close_ack`、`rtc_close_ms` | 是否收到 `session.closed`，以及主动关闭后等待的时间。收到关闭确认时也可能没有有效时长。 |
| 累计用量 | `rtc_usage_valid`、`rtc_usage_ms`、`rtc_usage_final` | 将服务端最近一次有效的累计 `usage.seconds` 转为毫秒。关闭事件中的有效数值优先。未收到数值时省略时长，不能把多次查询相加或当作账单。 |
| 画面选择 | `rtc_video_unchanged`、`rtc_video_refresh` | 自启动以来主动跳过重复画面的次数和相似画面成功刷新次数。主动跳过不算丢包，也不能证明远端已接收。 |
| 处理开销 | `rtc_video_sample_us`、`rtc_video_encoded`、`rtc_video_encode_ms` | 最近一次图像块比较耗时，单位微秒。后两项是自启动以来的编码次数和逐次取整后累计的编码毫秒数。 |

新媒体请求会重置阶段时延、用量和接收端报告。计算差值前核对启动编号及通话。USB 读取中断时先重新打开串口，读取 `status`，核对运行时间和启动编号。不要自动重发收费测试。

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

结合[工具说明](family-tools.zh-CN.md)使用 [body.py](usage.zh-CN.md)。串口命令不能代替删除、朗读或共享镜头的实体确认。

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
| `configure --search-file JSON` | 替换搜索服务和密钥后重启。先私下备份原配置并用 `--dry-run` 预检。见[搜索分流](configuration.zh-CN.md#单独使用-deepseek-搜索)。 |
| `configure --config JSON --agent-file MARKDOWN` | 替换服务配置并重启。Markdown 参数可选。检查服务就绪状态，避免输出凭证。 |
| `restore --backup VERIFIED_DIR` | 覆盖同一设备的全部 16 MiB。可能丢失之后的数据并恢复旧记录。核对镜像验证结果。 |
| `diagnose --command LINE` | 影响取决于传入命令。先查 `status`。 |

[local-agent-usb.py](../tools/local-agent-usb.py) · `python tools/local-agent-usb.py --port PORT OPERATION`

| OPERATION 与参数 | 影响和核对方式 |
|---|---|
| `export NEW_FILE` · `export NEW_FILE --v3` · `export NEW_FILE --legacy` | 导出私有原生备份、兼容 v3 或 v2 的副本。旧格式不能保存新增的照片关联。使用新路径。无法兼容时保留原生副本。 |
| `restore FILE` | 校验原生备份，替换可用数据库并重启。核对条数与 `memory check`。 |
| `import FILE` · `recover FILE` | 用旧 v2 数据替换可用数据库并重启。无法修复挂载失败的库。若拒绝，保留设备镜像。 |
| `provision --config JSON` · `forget` | 替换或删除服务配置，保留家庭记录。核对接受结果并重启生效。 |
| `reboot` | 丢弃临时上下文。重启后重新检查端口。 |

[配置](configuration.zh-CN.md) · [备份格式](storage.zh-CN.md) · [故障排查](troubleshooting.zh-CN.md)

## 读取功耗诊断

两条只读命令都返回 `PIKOO_POWER`。先检查 `pm`、`meter` 再使用计数。`locks` 表示 Pikoo 申请的性能锁引用数，每份同时锁定最高频率和禁止自动休眠。`blockers` 是下列活动位之和。即使为零，USB 数据连接（`usb_host=1`）和驱动锁也可能阻止自动休眠。`cpu_mhz` 是执行 USB 命令时的瞬时读数，电流需要外部仪表。

| 位值 | 含义 |
|---|---|
| 1、2、4、8 | Live、相机、旧视觉保留位、作品库 |
| 16、32、64、128 | 网络、音频、本地唤醒、显示 |
| 256、512、1024 | SD 操作、SQLite 操作、后台推理 |
| 2048、4096、8192 | USB 维护、启动、传感器 |

`button check` 抑制操作 15 秒。分别测试三键长短按，在结束前全部松开。诊断事件不授权通话、存图或删除。

圆板 `status` 中的 `wifi_saved` 是保存的网络数量，`wifi_setup` 表示正在[手机配网](configuration.zh-CN.md#wifi-setup)，`wifi_radio` 表示无线电是否开启。`button check` 中的 `K1K2.hold` 只验证手势，不开热点。配网时 USB 仅接受状态查询。

### 复核圆板背光

正常待机时，先关闭取景和作品库，等临时提示结束，再读 `status`。`screen_sleep=true` 表示面板休眠命令已发出且驱动未报告错误。`display_visible=false` 表示软件没有点亮画面。还要检查 `backlight_held_low=true`、`backlight_signal_high=false` 和 `backlight_errors=0`。前两项表示已锁定低电平且读取时未发现高脉冲，后一项是本次启动以来的背光操作错误数。

从待机发送 `display sample` 或 `display review`，本地样图显示约 15 秒，随后自动熄屏。此时不启动相机、识图或语音。显示样图时应能测到高脉冲，熄屏后再核对上述三项。USB 只在查询时取样。电池待机时是否透光要在暗处复核，不能从引脚读数推算整机电流。

## 圆板拍照诊断

`status` 提供 `profile` 和 `keys`。在标准圆板上，短按实体 K2 前后查看 `camera stats` 和 `session trace`。`snapshot_queued` 表示已接收的写入，`snapshot_saved` 表示已经核验成功回执。`snapshot_failed` 表示失败，`snapshot_uncertain` 表示结果未定，先到相册看过再决定是否另拍。`photo_links_waiting`、`photo_links_saved`、`photo_links_skipped` 分别统计等待、成功和跳过的经历关联。照片可以独立保存。`display_gap_p95_us` 和 `display_gap_max_us` 记录完整送屏的帧间隔，单位为微秒。

`snapshot_pending` 是尚未完成的保存数，包含正在写入和等待处理的回执。`snapshot_peak` 是开机以来的峰值。PSRAM 充足时从初始四张按需扩至 12 张。旧回执照常计数，不覆盖屏幕上的新结果。

在最后一帧发送后、下一次建连前查看 `network stats`。每次尝试在线通话都会重新统计接收反馈。`rtc_video_through` 是从本地首包到匹配接收报告中最高序号的跨度。`rtc_video_covered` 表示落在该范围内的帧末标记数，范围内仍可能有缺包。`rtc_video_fraction` 记录报告中的最大丢包比例，单位为 1/256。`rtc_video_nack` 和 `rtc_video_pli` 统计重传请求和图像丢失指示的消息数，不能直接换算成丢帧数。请求新图本身也不能证明发生丢包。

本地 `video check` 同时覆盖小图和分片大图。检查 `wire_out` 等于 `wire_in`、`bytes_out` 等于 `bytes_in`、`fu_parts` 非零，并收到六帧完整回调。此处的 `packet_loss` 或 `video_receive` 指向板上回环路径。运行 `video link` 时单独核对 `v_packets`、`v_markers`、`v_reports`、`v_through`、`v_covered` 和 `v_peak_loss`，与模型回答分开判断。

使用视频版，进入静音待机，关闭 Wi-Fi 和作品库。`video check` 使用本地合成媒体。**在线测试可能计费。** `video route` 检查已配置的网络路径。`video link` 将合成色条和合成音频发往 Live。`video card 224` 和 `video card 320` 各发起一次在线盲测，使用随机图形和静音音频，输入尺寸分别为 224 × 168 和 320 × 240。两种图都经正常路径缩到 128 × 96。`synthetic_ok` 表示有足够的送帧、非静音回答、正确的颜色和形状、提问与关闭回执。`video_unconfirmed` 表示无法确认图形，`partial` 表示链路验收不完整。测试不启动真实镜头、麦克风或外放。诊断命令和模型均不能触发快门。完成后恢复测试前的静音设置。详见[通话和拍照对照测试](stability.zh-CN.md#通话和拍照对照测试)。
