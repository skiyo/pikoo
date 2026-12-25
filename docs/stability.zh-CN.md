# 圆板故障追踪与实机验收

[English](stability.md) | **简体中文** · [圆板操作](audio-board.zh-CN.md) · [固件维护](firmware.zh-CN.md) · [文档目录](README.zh-CN.md)

适用于 `waveshare-audio-v1.1` 和 `camera_companion`。保留单模型、三帧均分和 `679/768` 阈值。下列行为需要在实际使用的板子、供电方式和外壳上验证。
## 出现意外拨号或接通后断开

先看 `status` 和 `session trace`。记录固件配置、启动编号、复位原因、通话编号、来源和首个断开原因。不要分享原始串口日志或私有配置。普通通话来自 `K3`。已确认的作品朗读是单独的 `file_read` 操作。重启、短按、点取景区或唤醒词都不能单独拨号。

接通音结束才采音。孩子先开口会跳过可选问候。检查 `microphone_mode=live`、`uploading` 和 `uploaded_samples` 增量。分清请求问候、收到声音和实际播出。先查首个故障原因，再考虑调整模型或增益。

## 实机记录

**真实通话会发送声音，可能共享画面并产生费用。** 使用测试物品、成年测试者和获准网络。采样工具只读允许的状态，不按键、不开麦测试、不拨号。将 PORT 替换为实际端口，每次使用新的私有输出文件。

```sh
python tools/stability.py watch --port PORT --setup both --seconds 259220 --out quiet.jsonl
python tools/stability.py audit quiet quiet.jsonl
python tools/stability.py watch --port PORT --setup both --seconds 120 --out wake-test.jsonl
python tools/stability.py audit wake-test wake-test.jsonl
python tools/stability.py watch --port PORT --setup both --seconds 10800 --out cycles.jsonl
python tools/stability.py audit cycles cycles.jsonl
python tools/stability.py watch --port PORT --setup both --seconds 3600 --out both.jsonl
python tools/stability.py audit matrix both.jsonl screen.jsonl camera.jsonl neither.jsonl
python tools/stability.py watch --port PORT --setup both --seconds 70 --out camera-chat.jsonl
python tools/stability.py audit camera-chat camera-chat.jsonl
```

- 安静待机需连续 72 小时无重启、联网、收音、推理或意外亮屏。独立的本地唤醒测试只能在明确开启的 USB 测试窗口内执行。
- 硬件矩阵要断电再改接线。`both`、`screen`、`camera`、`neither` 每种配置分别收集十次实体 K3 通话，使用对应的配置名称和输出文件。缺屏时禁止共享，缺摄像头时语音应可用。
- 循环验收需要连续 200 通都返回待机。另测拨号、对话、道别时手动挂断。重连或采样缺口会影响连续性判断。

## 同板相机与语音验收

在 K3 视频通话已经进入对话后启动 70 秒采样。期间定期和 Pikoo 交流。验收至少需要 60 秒连续记录，连接保持不变，本地画面、上传语音样本和实际视频提交均有增长。工具报告本地帧率中位数。另换一个简单形状，提问时不暗示答案，以检查模型是否看懂。

另做帧龄测试，保持原有授权。连续 820 毫秒的帧应仍可提交。连续三帧达到 1,300 毫秒时，共享标记应熄灭，本地画面和麦克风继续工作，`rtc_stale_runs` 增加一次。下一帧新画面成功提交时应在原连接恢复共享。换个物品检查新画面。主动制造的断流时段与连续传输验收分开统计。

以下场景分别采集。

1. 分别在前 1.5 秒和招呼期间开口，另测请求前的一声轻响只延迟招呼，确认首字、回答和工具回执。安静时最多一次招呼，开麦后约 20 秒道别。持续变动的画面不应延长空闲通话。
2. 反复关镜、开镜。对照 `rtc_permitted`、`rtc_sharing` 和 `rtc_frames` 增量。关镜后换物品，在新画面显示前不能有新增提交。分别看摄像机和麦克风标志。K3 挂断后两者均停止。
3. 给麦克风队列、处理器和网络施压。视频优先让路。曾共享成功的镜头恢复健康五秒后只能自动重试一次。手动关闭的镜头保持关闭。对照 `rtc_started`、`rtc_closed`、`rtc_mic`、`rtc_silence`。缺少关闭回执时不能确定用量。
4. 用同一套硬件、物品、网络和增益比较纯语音与视频。记录取景中位帧率、低分位、最长停帧、帧龄和音频间隔。目标为本地 15 FPS，无可避免的音频欠载或分配失败，内部可用内存至少 40 KiB，按键反馈 P99 不超过 150 毫秒，本地紧急停止 P99 不超过 100 毫秒。音频间隔超过 163 毫秒需定位。这些指标仍需实测。
5. K1 离线查看旧相册。测试重新打开、换卡、取消以及新页面确认。新通话不得新增照片或照片观察记录。删除测试只用可丢弃副本。
6. 在待播量稳定时，连续采样 `audio stats`，至少跨过几个 30 秒的播放环形缓冲周期。播放池占用应随待播峰值趋稳。反复用 K2 开关镜头，对比前、中、后的 `heap status`。分别记录本次开机历史最低水位和通话中实际采到的最低值，同时检查最大连续 DMA 块和分配失败计数。

摄像头、屏幕和发往服务端的视频要分开计量。每段连续共享期间，分别取 `camera_preview_frames`、`camera_display_frames` 和 `rtc_frames` 的增量，除以设备经过的秒数。自动暂停和持续时间要单列，即使后续恢复也要记录。本地取景目标是 15 FPS，远端视频使用独立的低频抽帧。

通话时用细密纹理做背景，多次切换主体颜色和形状，逐次核对回答。128 × 96 编码器在每秒抽一帧时的目标码率为 20 kbit/s，实际帧大小随内容变化。分开看 `rtc_video_slow` 和 `rtc_video_errors`。建议每隔一到两秒采样。即使屏幕持续刷新，连续五秒提交数没有变化也会使 `camera-chat` 检查失败。

视频编码使用一份 224 × 168 RGB565 副本、一份 128 × 96 I420 输入和 32 KiB 输出缓冲，合计 126,464 字节。纯语音跳过这三次分配。编码器、网络栈和相机本身还会另外占用内存。主机测试逐次注入分配失败，核对先前申请的块已释放，语音可继续。

### 核对开场插话

保持摄像头开启，用只有第一个词不同的两个问题，分别在招呼期间和招呼结束后测试。分开核对输入转写和回答。停顿时观察 `rtc_opening_pending_ms` 是否归零。暂存期间挂断后再拨，确认新通话不会收到旧声音。比较每轮前后的 `supply_gaps`、`local_gaps` 和 `i2s_errors`。

视频暂停时查 `session trace`。如果 `rtc_pressure` 是 `-3`，检查前一条 `rtc_idle_missed`。值 1 表示核心 0 长时间没有空闲，2 表示核心 1，3 表示两个核心，0 表示空闲监测未能注册。视频版本让后台 HTTPS 任务与核心 1 的空闲任务同优先级，验收时要同时施加后台请求负载。

麦克风待发达到 3 包或扬声器待处理达到 4 包，立即暂停新画面编码和提交，保留取景。麦克风积压 3 到 4 包持续 750 毫秒，或队列承压达到 200 毫秒且麦克风积压至少 5 包或扬声器积压至少 8 包，就切换为纯语音。麦克风达到 8 包或扬声器达到 16 包则立即切换。核对 `rtc_mic_queue`、`rtc_speaker_queue` 及 `rtc_pressure`，−8 表示上行，−9 表示下行。开场暂存量增加时，`rtc_tx` 与 `rtc_silence` 都应持续增长，仅发送静音包无法证明采音正常。

## 功耗验收

启用服务前用 `button check` 核对按键。每键长按 100 次，测试按住开机、组合键和采样中断。做 500 次待机恢复。分别检查 USB 和电池供电下的背光，用外部仪表测电池电流。

### 圆板换网验收

先读 `status` 确认待机，核对 `wifi_saved` 和 `wifi_radio`。按[手机配网步骤](configuration.zh-CN.md#wifi-setup)分别测试两种手机、输错密码、手动退出、等待 3 分钟、正确加入第二个网络及断电重启。用 10 个测试网络填满列表，重新连接末位网络。先取消添加第 11 个网络，确认顺序不变，再成功添加。重启后应只替换原倒数第二个网络。更新已有密码时不得移除其他网络。验证失败不替换旧网络，退出后 `wifi_setup` 和 `wifi_radio` 都关闭。隔离首选网络，长按 K1 测试备用网络，记录连接总耗时。所有已知网络都离线时，不得自行进入配网。测试通话可能计费，禁止留存真实网络名、密码和二维码。
