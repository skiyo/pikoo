# 实验板型与硬件插件

[English](hardware-profiles.md) | **简体中文** · [文档目录](README.zh-CN.md)

按交互选板。需要相机和触控时选[圆板](audio-board.zh-CN.md)，想做双眼表情选[双眼板](dualeye.zh-CN.md)，先试 USB 选 [ESP32-S3 Core 最小板](local-agent.zh-CN.md)。三者共用 [Agent Core](../firmware/core/README.zh-CN.md)。板型 JSON 选择接线、芯片和开机默认值，安装前先[核对实物](hardware.zh-CN.md)。

| 板型 ID | 默认编入 | 出厂启动默认 | 接线与验证 |
|---|---|---|---|
| `esp32s3-core` | 核心、USB；`--wifi` 可加入 Wi-Fi | 核心与 USB 可用；加入 Wi-Fi 后仍需凭证 | ESP32-S3、16 MiB Flash、8 MiB Octal PSRAM 与原生 USB |
| `waveshare-dualeye-1.28` | `wifi`、`button`、`audio`、`volume`、`wake`、`display` | 这些插件默认启用；语音需配置并解除静音 | 非触摸版，BOOT、两块 GC9A01 圆屏，ES7210／ES8311 |
| `waveshare-audio-v1.1` | `wifi`、`button`、`audio`、`volume`、`wake`、`display`、`touch`、`rgb`、`sd`、`camera` | 除 `sd` 默认关闭外，其余默认启用 | K1、K2 经 TCA9555，SKU 30499 对应 JD9853／AXS5106L；灯环为七颗 WS2812，卡槽为单线 SDMMC |

圆板采用 `camera_companion`，双眼板和最小板采用 `companion`。接线、服务配置和运行设置决定[可用性](capabilities.zh-CN.md)。[会话时序](conversation-lifecycle.zh-CN.md)

对照构建清单与 `status`，再在静音待机下查询[当前动作](capabilities.zh-CN.md)。`extensions` 是否包含插件、开机时是否启用以及当前能否使用，要分开核对。操作见[圆板](audio-board.zh-CN.md)、[双眼板](dualeye.zh-CN.md)和[最小板 USB](local-agent.zh-CN.md)。

## 选择构建

**为什么只有十个扩展开关，却有十三个硬件与交互插件？** [插件目录](../firmware/plugins/README.zh-CN.md)还包含 `body`、`session` 和 `eyes`。这些能力共用其他硬件。音频支持会话动作，双眼显示模式提供表情，`body` 报告当前能用的控制项。三者没有独立的 `extension` 开关。

激活 ESP-IDF 5.5.5，在仓库根目录执行。

```bash
bash tools/build-device.sh --board esp32s3-core
bash tools/build-device.sh --board esp32s3-core --wifi
bash tools/build-device.sh --board waveshare-dualeye-1.28
bash tools/build-device.sh --board waveshare-audio-v1.1
```

默认产物目录分别是 `firmware/build-core`、`firmware/build-dualeye` 和 `firmware/build-audio`。用 `PIKOO_BUILD_DIR` 为不同插件组合保留独立产物。唤醒构建使用模型及匹配策略。

通过 `--no-wifi`、`--no-button`、`--no-volume`、`--no-display`、`--no-touch`、`--no-audio`、`--no-wake`、`--no-camera`、`--no-rgb` 或 `--no-sd` 裁剪插件。裁去显示时还会裁去触控与相机。裁去音频时还会裁去唤醒和音量。不指定 `--board` 时默认构建 DualEye。[安装指南](getting-started.zh-CN.md) · [构建脚本](../tools/build-device.sh)

Audio Board 的显示插件对应 SKU 30499 的 JD9853 面板和 AXS5106L 触控。未保存方向时默认使用 90° 的 320 × 172 横屏。横屏可用 `rotate 90` 或 `rotate 270`，竖屏可用 `rotate 0` 或 `rotate 180`，此前保存的方向继续生效。先按[硬件说明](hardware.zh-CN.md)核对实物。DualEye 支持 `rotate 90` 与 `rotate 270`。

## 新板接入

在 [`firmware/boards/`](../firmware/boards/) 添加同名 JSON，再用 `--board <id>` 构建。配置指定 `platform`、`buses` 和 `devices`，用 `interaction` 选会话行为、用 `display_view` 选现有画面。例子见[圆板配置](../firmware/boards/waveshare-audio-v1.1.json)。`extensions` 中存在的键默认会编入固件，值为 `false` 时启动默认关闭。当前固件支持 SDK 配置中的 ESP32-S3、16 MiB Flash、Octal PSRAM 和原生 USB 基线。

- 圆板通过 `devices.buttons` 绑定 `camera` 和 `conversation`。双眼板使用单个 `devices.button`，角色为 `primary`。按接线选 `gpio` 或 `tca9555` 驱动。
- 屏幕配置注明驱动、引脚、面板数量、原生尺寸和默认方向。当前视图分别支持 GC9A01 双圆屏和 JD9853 单屏。音频配置注明 ES7210／ES8311 及共享总线；`sdmmc` 为现有单线 SD 总线。
- `status` 的 `drivers` 显示编入的实例、驱动和型号，同时报告 `interaction_preset` 和 `display_view`。插件开关与就绪状态仍由设备报告。圆板使用 `ov5xxx` 驱动 OV5640，`--no-camera` 可在构建时移除相机。

板型 ID 与 JSON 文件名相同。控制 I²C 的地址按 7 位填写。圆板 `line: 10` 表示 TCA9555 的 P12。`display_view` 选择受支持的面板布局，屏幕方向改的是呈现，按键 ID 选择输入角色。核对连接资源用 JSON，核对实际运行用 USB 状态。

## 通过 USB 管理扩展

运行 `python tools/device.py diagnose --port PORT --command status` 查看 `PIKOO_EXTENSIONS`。状态定义和覆盖顺序见[配置参考](configuration.zh-CN.md#插件开关的生效顺序)，开关命令见[使用指南](usage.zh-CN.md#usb-设置与恢复)。

先读 `drivers.<实例>.driver` 和 `model` 确认装配，再读 `interaction_preset` 和 `display_view`，最后确认对应插件是否 `ready`。`drivers` 描述已编入的实例，不能据此判断插头是否接好。

- DualEye 的 `display` 同时控制两个眼屏。圆板停用显示时会暂停触控检查。SPI 显示驱动的 `ready` 表示初始化成功，实际点亮、方向与图像需要现场核对。
- 停用 Wi-Fi 会关闭无线电并暂停远程任务，USB 本地记忆仍可用。停用音频会结束语音会话并停止唤醒。
- 停用音量只暂停增益调节，扬声器继续使用当前增益。

### Audio Board 1.47 寸显示

沿用 `display` 构建和运行开关。USB 状态显示 `display_panel: jd9853-1.47`、当前宽高和角度。右上角显示 Agent 名称和 Wi-Fi 信号。识别到电脑等 USB 数据主机时，会单独显示 USB 图标，串口状态也会报告 `display_usb_host`。只靠电池运行或使用仅供电的 USB 连接时，这个位置留空。屏幕的 USB 图标只报告数据主机连接。充电状态由板载充电灯指示。

在屏幕和触控均启用的空闲设备上，打开[原始 USB 串口](firmware.zh-CN.md)，逐行输入。前两条命令分别显示本地示例和复核测试页，每次 15 秒。在复核测试页显示期间执行最后一条命令，点一下控件。每次只记录一次触摸，检查下一点前需再次输入 `touch check`。

```text
display sample
display review
touch check
```

`PIKOO_TOUCH` 继续报告传感器原始坐标。`PIKOO_SCREEN_TOUCH` 报告当前方向下的逻辑坐标，复核测试页也会报告命中的控件。横屏的 4:3 图像区为 224 × 168。显示插件同步读取相机的 RGB565 帧。设备交互负责复核和确认，Agent 负责识图请求。

## Audio Board 存储卡

新圆板默认编入 `sd`，设备上初始关闭。插入 FAT 格式的卡，发送 `extension sd on`，等后台挂载后查询 `status`。成功时 `PIKOO_EXTENSIONS` 显示 `sd: ready` 和 `sd_capacity_bytes`。失败时查看 `sd_error`，重新插卡后再次发送 `extension sd on` 可以重试。拔卡前发送 `extension sd off`，等 `sd_busy: false` 和 `sd_mounted: false` 后再拔卡。

挂载点为 `/sdcard`。首次启用文件保存需要单独同意。挂载失败不会格式化。详见[挂载、授权和安全卸载](files.zh-CN.md)。

## 台架验收

先按[使用指南](usage.zh-CN.md#尝试本地工具)在静音待机完成 USB 记忆的写入、重启读回和清理。然后按目标硬件追加检查。

- **Core 最小板：** 验证 USB 和离线记忆。带 `--wifi` 的构建可在网络、设备时间、推理与搜索就绪后运行 USB 文本搜索，查看返回来源。
- **DualEye：** 检查本地唤醒、BOOT 手势、两眼显示、音量及独立左右动作。记录模型策略和镜像。
- **圆板** 在开启唤醒并关闭相机后，对比两次待机采样。应看到 `microphone_mode: local_wake`、`live_open: false`，且 `uploaded_samples` 不变。分别验证冷启动问候、本地唤醒、K2 通话和断线恢复。关闭相机后再试熄屏对话。显示与触控样例在屏幕点亮时检查。用测试卡检查挂载、卸载、恢复和缺卡报错。
  - 安装相机后，分别试[从待机和通话中操作 K1](parallel-vision.zh-CN.md)。前者应只在本地取景，后者应保留原有语音连接。
  - 无屏或无法确认复核条件时，检查保存和发送图片均不能成功。另行验证语音。[逐组记录硬件组合](stability.zh-CN.md)。

[验证结果](release.zh-CN.md)要注明 PCB 修订、插件组合、固件版本及源码提交或二进制哈希。

[微雪 Audio Board v1.1 原理图](https://files.waveshare.com/wiki/ESP32-S3-AUDIO-Board/ESP32-S3-AUDIO-Board_1.1.pdf) · [SKU 30499 屏幕规格](https://docs.waveshare.net/1.47inch_Touch_LCD/)
