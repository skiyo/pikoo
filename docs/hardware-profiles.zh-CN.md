# Pikoo 板型与外设

[English](hardware-profiles.md) | **简体中文**

三种板型共用同一套 Agent。板型配置负责装配外设和选择默认插件。实际能力还取决于接线、运行时开关以及服务是否就绪。概念分层见[架构](architecture.zh-CN.md)，实物接线见[硬件](hardware.zh-CN.md)。

| 板型 | 默认编入的硬件插件 | 使用前提 | 验证范围 |
|---|---|---|---|
| `esp32s3-core` | 核心固件与 USB 控制台。Wi-Fi 可用 `--wifi` 加入 | ESP32-S3、16 MiB Flash、8 MiB Octal PSRAM、原生 USB。离线记忆通过 USB 操作 | 软件检查与固件构建。对应台架包的实机状态见其清单 |
| `waveshare-dualeye-1.28` | Wi-Fi、BOOT 键、音频、音量、本地唤醒和双眼显示 | 微雪非触控版、两块 240 × 240 圆屏，唤醒使用匹配的模型与策略。语音需要网络和 Live | 历史 DualEye 语音与身体控制数据对应具体镜像 |
| `waveshare-audio-v1.1` | Wi-Fi、K2、音频、音量、本地唤醒、单屏、触控、RGB 和 microSD。microSD 启动默认关闭 | 核对圆板修订版、扬声器和可选屏幕 SKU。活动对话需要网络和 Live | 无屏 SDK 台架镜像验证了音量、配置优先级、离线记忆及 microSD。屏幕、触控及真实 Live／LLM／Search 联调待验 |

主干源码和 GitHub Actions 台架包以各自的提交与清单为准。已发布的 2.0.0 对应较早的 DualEye 基线。证据和产物索引见[验证与发布](release.zh-CN.md#按环境理解证据)。

圆板冷开机先本地问候，Live 就绪后开始对话采音。连续 30 秒无交流后关闭 Live，播放本地退场语音，再关闭 Wi-Fi、屏幕和灯环。待机音频只供内置 Hi Pikoo 唤醒模型使用。短按 K2 可以唤醒圆板并提示摄像头未就绪。拍照、预览、确认上传和识图需接入相机。

## 选择构建

激活 ESP-IDF 5.5.5，在仓库根目录执行。

```bash
bash tools/build-device.sh --board esp32s3-core
bash tools/build-device.sh --board esp32s3-core --wifi
bash tools/build-device.sh --board waveshare-dualeye-1.28 "$PWD/models/hi-pikoo/hi_pikoo.tflite"
bash tools/build-device.sh --board waveshare-audio-v1.1
```

默认产物目录分别是 `firmware/build-core`、`firmware/build-dualeye` 和 `firmware/build-audio`。用 `PIKOO_BUILD_DIR` 为不同插件组合保留独立产物。唤醒构建使用模型及匹配策略。

用 `--no-wifi`、`--no-button`、`--no-volume`、`--no-display`、`--no-touch`、`--no-audio`、`--no-wake`、`--no-rgb` 或 `--no-sd` 裁剪对应插件。`--no-display` 同时裁去触控，`--no-audio` 同时裁去唤醒及音量调节。未传 `--board` 时仍构建 DualEye。安装及产物校验见[快速开始](getting-started.zh-CN.md)。

Audio Board 的显示插件对应 SKU 30499 的 JD9853 面板和 AXS5106L 触控。未保存方向时默认使用 90° 的 320 × 172 横屏。横屏可用 `rotate 90` 或 `rotate 270`，竖屏可用 `rotate 0` 或 `rotate 180`，此前保存的方向继续生效。先按[硬件说明](hardware.zh-CN.md)核对实物。DualEye 支持 `rotate 90` 与 `rotate 270`。

## 新板接入

在 [`firmware/boards/`](../firmware/boards/) 添加同名 JSON，再用 `--board <id>` 构建。配置指定 `platform`、`buses` 和 `devices`，用 `interaction` 选会话行为、用 `display_view` 选现有画面。例子见[圆板配置](../firmware/boards/waveshare-audio-v1.1.json)。`extensions` 中存在的键默认会编入固件，值为 `false` 时启动默认关闭。当前固件支持 SDK 配置中的 ESP32-S3、16 MiB Flash、Octal PSRAM 和原生 USB 基线。

- 换接线时只改 JSON。K2 对应 `button` 的 `shutter` 角色，输入可选 `gpio` 或 `tca9555`。
- 屏幕配置注明驱动、引脚、面板数量、原生尺寸和默认方向。当前视图分别支持 GC9A01 双圆屏和 JD9853 单屏。音频配置注明 ES7210／ES8311 及共享总线；`sdmmc` 为现有单线 SD 总线。
- `status` 的 `drivers` 显示编入的实例、驱动和型号，同时报告 `interaction_preset` 和 `display_view`。插件开关与就绪状态仍由设备报告。OV5xxx／OV5640 先用模拟配置验证注册和就绪。

## 通过 USB 管理扩展

运行 `python tools/device.py diagnose --port PORT --command status` 查看 `PIKOO_EXTENSIONS`。状态定义和覆盖顺序见[配置参考](configuration.zh-CN.md#插件开关的生效顺序)，开关命令见[使用指南](usage.zh-CN.md#usb-设置与恢复)。

- DualEye 的 `display` 同时控制两个眼屏。圆板停用显示时会暂停触控检查。SPI 显示驱动的 `ready` 表示初始化成功，实际点亮、方向与图像需要现场核对。
- 停用 Wi-Fi 会关闭无线电并暂停远程任务，USB 本地记忆仍可用。停用音频会结束语音会话并停止唤醒。
- 停用音量只暂停增益调节，扬声器继续使用当前增益。

### Audio Board 1.47 寸显示

沿用 `display` 构建和运行开关。USB 状态显示 `display_panel: jd9853-1.47`、当前宽高和角度。右上角显示 Agent 名称和 Wi-Fi 信号。识别到电脑等 USB 数据主机时，会单独显示 USB 图标，串口状态也会报告 `display_usb_host`。只靠电池运行或使用仅供电的 USB 连接时，这个位置留空。实际充电看板载充电灯。

以下命令用于检查页面。两条显示命令各打开 15 秒本地测试图，复核页两侧的控件用于验证未来相机流程的触控位置。诊断期间只显示本地图案并报告坐标。

```sh
python tools/device.py diagnose --port PORT --command 'display sample'
python tools/device.py diagnose --port PORT --command 'display review'
python tools/device.py diagnose --port PORT --command 'touch check'
```

`PIKOO_TOUCH` 继续报告传感器原始坐标。新增的 `PIKOO_SCREEN_TOUCH` 报告当前方向下的逻辑坐标，复核测试页也会报告命中的控件。横屏的 4:3 图像区为 224 × 168。插件同步读取带像素步长的 RGB565 帧，以便后续相机插件提供预览及照片。采集、保存、确认和上传由独立的相机流程负责。

## Audio Board 存储卡

新圆板默认编入 `sd`，设备上初始关闭。插入 FAT 格式的卡，发送 `extension sd on`，等后台挂载后查询 `status`。成功时 `PIKOO_EXTENSIONS` 显示 `sd: ready` 和 `sd_capacity_bytes`。失败时查看 `sd_error`，重新插卡后再次发送 `extension sd on` 可以重试。拔卡前发送 `extension sd off`，等 `sd_busy: false` 和 `sd_mounted: false` 后再拔卡。

挂载点为 `/sdcard`。当前版本检查卡和文件系统，挂载失败不会格式化。设备不会创建或读取卡上的用户文件，也不向模型提供存储卡文件工具。Agent 的记忆与服务凭证继续保存在板载 Flash。

## 台架验收

先按[使用指南](usage.zh-CN.md#尝试本地工具)在静音待机完成 USB 记忆的写入、重启读回和清理。然后按目标硬件追加检查。

- **最小 Agent：** 验证 USB 和离线记忆。带 `--wifi` 的构建可在网络、设备时间、推理与搜索就绪后运行 USB 文本搜索，查看返回来源。
- **DualEye：** 检查本地唤醒、BOOT 手势、两眼显示、音量及独立左右动作。记录模型策略和镜像。
- **Audio Board：** 比较两次待机状态的 `uploaded_samples`，并确认 `microphone_mode: local_wake` 与 `live_open: false`。分别验证冷启动问候、本地唤醒、K2 短按提示、关屏对话和断网回退。显示与触控样例在屏幕点亮时检查。用测试卡检查挂载、卸载、恢复和缺卡报错。

将结果关联到 PCB 修订、插件组合、固件版本及源码提交或镜像哈希。查阅已记录的[实机证据](release.zh-CN.md#实机与构建记录)。

[微雪 Audio Board v1.1 原理图](https://files.waveshare.com/wiki/ESP32-S3-AUDIO-Board/ESP32-S3-AUDIO-Board_1.1.pdf) · [SKU 30499 屏幕规格](https://docs.waveshare.net/1.47inch_Touch_LCD/)
