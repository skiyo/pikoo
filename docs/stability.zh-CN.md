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

以下虚构片段表示一次 K1 唤醒。问候请求已经发出，在截止时间前仍未收到有效语音。`file_read` 表示用户确认朗读作品后发起会话。安静环境下自行拨号，以及拆掉模块后接通即断开，两个现场问题都仍需实机证据才能定因。

```text
PIKOO_EXTENSIONS {"boot_id":17,"session_id":3,"wake_source":"K1","last_session_phase":"greeting","last_disconnect_reason":"greeting_timeout","greeting_requested":true,"greeting_audio_received":false}
PIKOO_SESSION {"boot":17,"session":3,"ms":82130,"event":"K1","value":1000}
```

先采集会话记录，再静音做[记忆与存储卡诊断](usb.zh-CN.md)。静音会改变当前会话状态。

| 观察到的信号 | 如何排查 |
|---|---|
| `boot_id` 改变 | 检查 `reset_reason`，所有复位都先待机，应有 `boot_auto_allowed=false`。 |
| 新 `session_id` | 查看 `wake_source`，包括 `K1`、`USB`、选配 `keyword`、`photo_resume` 或 `file_read`。出现 `power_on` 应核对固件。 |
| `keyword` | 对照命中的三帧均分 `wake_score_at_trigger` 和触发音频块的归一化 `wake_audio_rms`。后者表示数字信号电平，不能代表室内声压。检查 `wake_errors`、`audio_rx_errors` 和附近的设备提示音。 |
| `K1` | 核对 `button_duration_ms` 至少为 1000，排查 `key_bus_error`。三键共用一次读取，失败或间隔超过 100 毫秒后必须松开。 |
| 响过接通音 | 查看 `last_session_phase` 和 `last_disconnect_reason`。接通音只表明 Live 已报告启动。第一项结束原因保留到下次会话，清理动作不会覆盖它。 |
| 没有问候 | 先看 `wake_source`，独立拍照播报会跳过问候。普通通话中 `greeting_requested` 表示问候指令写入成功，`greeting_audio_received` 表示收到有效语音。接通音期间提前收到语音时不会重复请求，可能出现 false / true。 |
| 代理端仍有连接 | 分别看 `live_open` 和 `vision_stage`。圆板先停止真实麦克风上传并阻止继续发送。已连接的 WebSocket 最多等 400 毫秒正常关闭，随后中断阻塞的收发。网络仍可用时再给 TCP 留出 120 毫秒。[未完成的识图仍可使用 Wi-Fi](../firmware/platform/esp32/main/round_lifecycle.inc)。远端是否关闭要在代理端核对。 |
| 接入外设后 TLS 出错 | 对比建连时片内 DMA 可用字节数 `dma_free` 和最大连续块 `dma_largest`。同次启动中 `dma_alloc_failures` 增加表示有 DMA 分配失败，需结合组件日志和会话阶段定位。CONNECT 200 只说明代理接受了隧道请求。 |
| 任务或存储异常 | `session_progress` 表示会话循环近期有进展。`task_failures` 是[故障位图](../firmware/platform/esp32/main/task_health.hpp)。`memory_mode=session_only` 时参考[家庭数据恢复](context-memory.zh-CN.md)。 |

重启会清空事件环。NVS 保留未稳定启动计数和每次异常启动的首个故障摘要。`previous_boot_fault` 可能早于上一次启动。稳定运行 30 秒后清除计数，启动记录不会触发通话。

## 从首个原因定位

| 信号 | 检查点 |
|---|---|
| `wifi_unavailable`、`wifi_lost`、`clock_timeout`、`connect_timeout` | 从拨号到 Live 确认启动共用 20 秒。核对 Wi-Fi、校时、代理、TLS 和当前通话链路。遇到 `clock_timeout` 先检查 DNS 和出站 UDP 123，再查媒体连接。 |
| `live_start_timeout`、`start_send_failed` | WebSocket 已连通。检查 `start_sent`（本地发送成功）、`first_live_message`（首个完整文本回包）和 `live_started`（有效启动确认）。前两项均不能单独证明 Live 已就绪。 |
| `dns_error`、`tcp_error`、`socket_error`、`proxy_error`、`tls_timeout` | 查看失败前的数值事件，区分域名解析、TCP、套接字等待、代理协商和 TLS 握手。代理返回 HTTP 200 仅说明隧道已建立。 |
| `authentication`、`rate_limit`、`tls_error`、`websocket_error`、`remote_close`、`live_protocol` | 分别排查认证、限流、TLS、传输、远端关闭和服务事件。`ws_close_code=0` 表示未取得关闭码。 |
| `cue_failed`、`cue_timeout`、`speaker_prepare`、`speaker_write` | 接通音有独立的 3 秒期限。核对 `audio_tx_errors`。已经听到部分声音仍可能在末尾失败。 |
| `greeting_enqueue_failed`、`greeting_send_failed` | 区分本地排队失败和实际发送失败。 |
| `greeting_timeout`、`greeting_drain_timeout`、`early_audio_full` | 首个有效音频限时 10 秒，从首个有效音频开始播放及排空再限 10 秒。提前到达的音频最多暂存约 2 秒。 |
| `microphone_start`、`microphone_read`、`queue_overflow`、`*_stall` | 查看采音错误、队列编号和对应任务。修复后通过下一次主动唤醒验证可恢复性。 |
| `standby`、`muted`、`K1_exit` | 正常返回、静音或手动挂断。长按 K1 也可以取消连接。 |

问候失败保持停麦，尝试短音和琥珀色反馈后回待机，不自动重拨。提示音后为可选唤醒留 500 毫秒保护期。[时序](conversation-lifecycle.zh-CN.md)

圆板核实 Wi-Fi 地址后才启动 SNTP，直接向 `time.cloudflare.com` 校时。按默认构建参数，2.1 秒后时钟仍无效才切换一次到 `ntp.aliyun.com`。时间服务能看到请求来源 IP，校时请求不包含语音、照片、Wi-Fi 凭据或模型密钥。手机配网和离线待机不启动校时。通话总期限仍为 20 秒，TLS 证书校验保持开启。

## 可选硬件

`display_health` 和 `camera_health` 使用 `not_probed`、`ready`、`missing`、`fault`、`disabled`、`recovering`。对应的 `*_present` 只有在就绪或缺失时返回布尔值，其他状态为 null。相机任务存在不等于检测到了传感器，语音启动不会主动打开镜头。

SKU 30499 需模块应答、传输正常、背光有效，每一步核对同一张完整渲染的照片。等待 600 毫秒后点 ✓ 或重新短按 K3。无屏幕禁止发送和保存。触控读取异常不算松手。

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

1. **安静待机**　未静音、关闭唤醒和相机，确认 `microphone_mode=off`。设备和主机均记录满 72 小时。推理、命中、联网、采音、拨号、上传均不应增加。重启或超过 10 秒的采样空白不通过。另在断开 USB 时测电流。
2. **本地命中隔离**　静音待机发送 `extension wake on`、`wake test on`、`unmute`，核对 `wake_test=true`、本地推理进度和至少一次命中。不得拨号、回铃或上传。五分钟内用 `mute`、`wake test off`、`extension wake default`、`unmute` 恢复。
3. **连续会话**　在同一次启动内从待机开始，主动唤醒、等问候结束、完成对话并返回待机各 200 次。让采集器分别观察到聊天和待机。另由人核对延迟声音、串音和交互质量。
4. **硬件矩阵**　按 `both`、`screen`、`camera`、`neither` 分组，每组分别用 K1、USB、显式启用的唤醒词呼叫各十次。另测每组十次上电零自动呼叫。
5. **独立故障实验**　在可控测试环境中让 Live 不返回问候、延迟首帧或断线，分别验证提示、真实 `uploaded_samples` 零增量和待机。单独验证音频输入输出故障、触控失效、无 SD、模型不可用时 K1 仍可用，以及连续短启动保护。家庭背景音与成人、儿童正常唤醒分开统计，只记录次数、时间和判定。人工检查复核画面和听感。

[主机测试](development.zh-CN.md)覆盖确定性模拟场景。实机通过还需要上述现场记录，真实服务连接可能产生费用。

### 验证圆板空闲道别

分别在关闭相机、取景、复核和结果页验证。发言和任务结束后，空闲 20 秒进入 `farewell`，再过最多 10 秒回待机。确认识图后等播报结束再计时，确认通话退出后画面保留。

启用唤醒且就绪时听辨“Hi, Pikoo”，否则应提醒长按第一个按钮。长按 K1 直接挂断，确认不会再自动呼叫。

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
| `review` | 主机和设备都达到 30 分钟，无线网络关闭。`review_version` 为正且不变，`review_rendered=true` 且拍摄计数不变。从 `confirmation_ready=true` 开始，变暗后要求 `screen_dim=true` 且 `confirmation_ready=false`。 | 保留同一张照片，不触碰，30 秒后应变暗。第一次轻触只恢复亮度，另做测试。 |
| `camera-chat` | `camera_photos` 至少新增 100，同一通话持续有效，`uploaded_samples` 增长，连接、预连接和错误计数不变 | 双向听感和麦克风指示是否正常 |

复核图完整显示至少 600 毫秒且仍然明亮时开始采集。变暗后不要操作，采样间隔至多 10 秒。`quiet` 日志要有音频、相机、照片阶段与网络连接数。屏幕存在时还要记录休眠、可见性、背光锁低、引脚电平和错误计数。缺字段不能验收。`body-soak.py` 仅供旧设备诊断。

### 用同一块板对比两个版本

1. 使用同一块板、相同光照、曝光和场景。在没有通话的条件下，分别计时从操作 K2 到看到首帧的耗时。固件提供 `camera_first_frame_ms` 时也一并记录。审计按 `camera_display_frames` 增量和设备经过的时间计算各段帧率，取中位数 `median_fps`。使用等长采样窗口，新版中位数至少达到基线的 90%。若旧版会自动关闭或缺少计数器，另取相同短时段独立计帧，注明方法。新版仍需完成两组各 30 分钟检查。两种本地模式都要求 Live 尝试、识图确认和音频上传样本为零增量。
2. 在同一次通话中用 K3 拍摄 100 次，每次触屏重拍。保持交谈避免正常超时。核对收音、播放、队列错误、帧率和重连。最后保持取景并停止说话，核对 20 秒道别。
3. 用测试图片确认识图，等待期间询问无关问题。再从待机发起，分别覆盖 Live 先就绪和识图先返回。查看 `active_transports`、`vision_reuse`、`vision_preconnects`、`vision_result_ms`、`vision_audio_ms`。用 `session trace` 区分 `vision_accepted`、首个有效声音和 `vision_drained`。独立模式在排空前 `uploaded_samples` 不得增长。识图中长按 K1，检查语音停止、照片保留，迟到结果不会重新拨号。另开一通，让一段播报跨过提交后 15 秒，确认没有提前挂断，排空后再开麦。连续追问两次，核对回复和上传计数。挂断后在同一结果页用 K1 重开，检查只补发一次引用文字，确认次数不增加。
4. 连续取消和重拍 100 次，核对 `vision_cancelled`、`vision_stale` 并听辨是否混入旧答案。分别断开 Live、在正常通话中模拟识图失败，确认重试都要新手势。用 256 KiB JPEG 同时执行普通推理，记录 `internal_min`、`internal_largest`、`psram_peak`、`vision_stack_free` 和 `http_deferred`，对比旧版语音与识图时延。要求无复位、卡死和未经确认的上传。

通话内拍摄 100 次这组使用重拍即可完成，全程可以不发送照片。在线识图另做一组，事先确认发送次数，选取不含隐私的拍摄对象。**取消无法撤回已发送的数据。** [追踪交付事件](usb.zh-CN.md#相机与语音诊断) · [主机静默检查](development.zh-CN.md#相机和语音的静默回归)

定时采样无法证明实际播报内容，也可能漏掉两次采样间的短暂变化。请同时检查事件轨迹、屏幕和实际听感。[操作](camera.zh-CN.md) · [任务协作](architecture.zh-CN.md)

## 功耗验收

启用服务前先运行 `button check`，逐一短按三键，核对键帽、松键和组合键。两枚长按键各开关 100 次，拍照和确认 100 组。覆盖提前按 K3、跨页按键和压键启动，要求误传为零。长按达到一秒后 150 毫秒内应出现反馈。

比较 `bdd51e5` 与候选固件，保持装壳、电池电压、卡片和设置相同。断开 USB，在电池供电路径用外部电流表记录平均值、峰值、测量时长与唤醒配置。待机低于 10 mA 是目标值。实测 500 次休眠恢复，连续 72 小时无意外拨号、重启、任务停滞或持续内存泄漏。复核 USB 重连、屏幕与音频恢复、取景中位帧率下降不超过 10%。USB 计数和虚拟时钟测试无法证明电池电流或续航。

### 圆板换网验收

先读 `status` 确认待机，核对 `wifi_saved` 和 `wifi_radio`。按[手机配网步骤](configuration.zh-CN.md#wifi-setup)分别测试两种手机、输错密码、手动退出、等待 3 分钟、正确加入第二个网络及断电重启。用 10 个测试网络填满列表，重新连接末位网络。先取消添加第 11 个网络，确认顺序不变，再成功添加。重启后应只替换原倒数第二个网络。更新已有密码时不得移除其他网络。验证失败不替换旧网络，退出后 `wifi_setup` 和 `wifi_radio` 都关闭。隔离首选网络，长按 K1 测试备用网络，记录连接总耗时。所有已知网络都离线时，不得自行进入配网。测试通话可能计费，禁止留存真实网络名、密码和二维码。

### 大快门和照片记忆验收

先静音待机，用 `touch calibrate` 核对五点，再用 `touch trace` 核对四角、白圈、对勾、空白处与左右滑动。使用无隐私的测试卡片和独立存储卡。检查 30 秒变暗后首次触摸和 K3 都只恢复亮度。只在允许付费的环境确认识图。核对滑出对勾会取消、同时触摸和按 K3 不发送、单次有效确认只发送一次。实测取景帧率、亮度、电池电流、换卡和满卡，分别核对绿勾和金星。重启后试问旧照片，切换到无记忆的另一张，检查不串图。验证三种删除范围、旧备份和错误签名。

## 并发负载验收

用同一块圆板、测试照片、服务配置、网络和存储卡对比 `1f90580` 与候选版本。保留两份应用镜像。故障注入只用测试素材。`tools/check.sh` 模拟延迟回执、SQLite 中断、显示任务停滞、过期帧、签名文件删除和 Wi-Fi 排序写入失败。模拟相机循环只能验证图像引用能否释放。真实 DMA、功耗和声音时序要在板上测量。

1. 先用电池待机，确认没有主动联网和采音。再接 USB 读取[只读计数器](usb.zh-CN.md)。分别在空闲、Live 与识图及推理并发时保存 `heap status` 和 `tasks status`。两版用相同的内部 8 位可访问内存口径，可用余量初步目标为空闲 95 KiB、高负载 40 KiB。
2. 确认允许调用付费服务后，在一次通话内连续确认 20 张照片，期间增加待办并忘记无关偏好。确认前取消的图片不得发送。挂断后等 `storage stats` 显示积压已清空，核对记录，进入维护模式执行 `memory check --deep`。SD 原图另行核对。空测试卡和无卡各测一轮。
3. 采集 `perf status`、`camera stats`、`audio stats`。目标是会话处理 P99 ≤ 20 毫秒，长按达到阈值后反馈 P99 ≤ 150 毫秒，本地停播停采 P99 ≤ 100 毫秒。另测实际反馈和静音时间。音频充足时本地中断、会话同步等待 Flash 的目标均为零。取景中位目标 15 FPS，较基线下降不超过 10%。结合 `network stats` 区分新建和复用连接，分开统计握手与模型等待的 P50/P95。
4. 验证 K2 恢复，执行 500 次实机休眠唤醒，测手机配网与漫游后 NVS 写入故障。连续运行 72 小时，要求无意外拨号、重启和持续内存下降。拔掉 USB 另测电池电流。构建成功不能替代以上实机验收。
