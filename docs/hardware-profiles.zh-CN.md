# Pikoo 板型与外设

[English](hardware-profiles.md) | **简体中文**

三种固件使用同一个设备端 Agent，包含身份、会话、持久记忆、工具执行和 Live、LLM、Search 服务接口。板型决定是否装配 Wi-Fi、音频、音量、显示、按键等硬件扩展。

| 板型 | 默认硬件与交互 | 产物 |
|---|---|---|
| `waveshare-dualeye-1.28` | 非触控 DualEye、BOOT 键、Live 语音、两块 240 × 240 圆屏、本地 “Hi, Pikoo” 唤醒 | 已发布的 2.0.0 是较早的 DualEye 基线。扩展开关等新功能需从此版本源码构建 |
| `waveshare-audio-v1.1` | 微雪圆形 Audio Board v1.1、K2 用户键、Live 语音、SKU 30499 单屏和触控、RGB 灯环及可选 microSD | 源码构建或同版本 GitHub Actions 台架 ZIP |
| `esp32s3-core` | ESP32-S3、16 MiB Flash、8 MiB Octal PSRAM、原生 USB，支持 USB 文本和本地记忆 | 源码构建或同版本 GitHub Actions 台架 ZIP |

新圆板默认按键对话。长按 K2 约一秒开启或结束会话。待机时关闭麦克风 ADC 和 I²S 接收，Live 就绪后开始采集。断网结束会话，恢复联网后可再次长按发起。短按预留给拍照。当前台架固件没有拍摄、上传或识图功能，触控用于检查原始坐标。

## 选择构建

激活 ESP-IDF 5.5.5，在仓库根目录执行。

```bash
bash tools/build-device.sh "$PWD/models/hi-pikoo/hi_pikoo.tflite"
bash tools/build-device.sh --board waveshare-audio-v1.1
bash tools/build-device.sh --board esp32s3-core
# 为最小 Agent 加装 Wi-Fi
bash tools/build-device.sh --board esp32s3-core --wifi
# 为最小 Agent 加装 Wi-Fi
bash tools/build-device.sh --board esp32s3-core --wifi
```

默认产物目录分别是 `firmware/build-dualeye`、`firmware/build-audio` 和 `firmware/build-core`。独立输出目录用 `PIKOO_BUILD_DIR`。可用 `--no-wifi`、`--no-button`、`--no-volume`、`--no-display`、`--no-touch`、`--no-audio`、`--no-wake`、`--no-rgb` 或 `--no-sd` 裁剪对应扩展。关闭屏幕会同时裁去触控，关闭音频会同时裁去唤醒和音量调节。包含唤醒的构建使用模型及匹配策略。校验下载、核对实物、备份和安装见[快速开始](getting-started.zh-CN.md)。

面板尺寸、偏移和方向由板型配置决定。Audio Board 的屏幕构建对应 SKU 30499 的 172 × 320 JD9853 面板及 AXS5106L 触控。Audio Board 支持 `rotate 0`、`rotate 180`。DualEye 支持 `rotate 90`、`rotate 270`。

## 通过 USB 管理扩展

```bash
python tools/device.py diagnose --port PORT --command 'status'
python tools/device.py diagnose --port PORT --command 'extension display off'
python tools/device.py diagnose --port PORT --command 'extension display on'
```

`PIKOO_EXTENSIONS` 中，`absent` 表示未编入，`disabled` 表示停用，`ready` 表示驱动就绪，`unavailable` 表示不可用。Wi-Fi 还会显示 `needs_config` 或 `connecting`。DualEye 的 `display` 同时控制双眼。可切换当前构建已编入的 `wifi`、`audio`、`volume`、`wake`、`display`、`button`、`touch`、`rgb`、`sd`，操作立即生效并保存。发送 `extension wifi off` 会关闭无线电并暂停远程任务。USB 本地记忆仍可用。发送 `extension volume off` 会停用音量调节，扬声器沿用当前增益。停用音频会结束语音会话并停止唤醒。停用显示会暂停触控检查。SPI 屏驱动没有回读，驱动就绪后仍需目视确认点亮和显示正常。

## Audio Board 存储卡

新圆板默认编入 `sd`，设备上初始关闭。插入 FAT 格式的卡，发送 `extension sd on`，等后台挂载后查询 `status`。成功时 `PIKOO_EXTENSIONS` 显示 `sd: ready` 和 `sd_capacity_bytes`。失败时查看 `sd_error`，重新插卡后再次发送 `extension sd on` 可以重试。拔卡前发送 `extension sd off`，等 `sd_busy: false` 和 `sd_mounted: false` 后再拔卡。

挂载点为 `/sdcard`。当前版本检查卡和文件系统，挂载失败不会格式化。设备不会创建或读取卡上的用户文件，也不向模型提供存储卡文件工具。Agent 的记忆与服务凭证继续保存在板载 Flash。

## 台架验收

- 各板型均可进入 USB 静音待机，用 `agent memory {"group":"memory","operation":"add","entry":"台架测试"}` 保存临时条目。重启后再进入静音待机，用 `list` 读回，测试后用 `remove` 删除。验证本地记忆无需服务配置。
- 配好 Wi-Fi、设备时间、推理和搜索后，静音待机时用 `agent ask 请搜索一个当前事实并给出来源` 验证来源。停用搜索服务后，推理工具收到 `search_unavailable`，设备无需联系搜索服务。断网时 USB 文本请求返回不可用。
- 在新圆板用 `display sample` 查看 4:3 样图和圆形标记，用 `touch check` 读取一次触控坐标。比较两次待机 `status` 的累计 `captured_samples`，验证 K2 长按开始和停止会话、关屏后继续对话以及断网停采样。用测试 microSD 验证挂载、容量、关闭、重新启用和缺卡报错。
- 在旧板验证本地唤醒、BOOT 手势、双眼和同样的记忆与搜索任务。记录板卡实物修订版、固件源码或哈希。台架 ZIP 标注构建和布局检查，实机验收状态为待验证。

[微雪 Audio Board v1.1 原理图](https://files.waveshare.com/wiki/ESP32-S3-AUDIO-Board/ESP32-S3-AUDIO-Board_1.1.pdf) · [SKU 30499 屏幕规格](https://docs.waveshare.net/1.47inch_Touch_LCD/)
