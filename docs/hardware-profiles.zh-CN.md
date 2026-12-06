# Pikoo 板型与外设

三种固件共用设备端 Agent，包含身份、会话、推理、持久记忆、搜索及工具执行。搜索服务可替换，关闭服务后搜索工具返回不可用。USB 可以在没有语音或显示的设备上直接验证记忆，也可以在 Wi-Fi 和服务可用时提交文本问题。

| 板型 | 默认装配 |
| --- | --- |
| `esp32s3-core` | ESP32-S3、16 MiB Flash、8 MiB Octal PSRAM，使用原生 USB，无外设驱动 |
| `waveshare-dualeye-1.28` | 原非触控双眼板、原按键、实时语音、双眼和 Hi Pikoo 唤醒 |
| `waveshare-audio-v1.1` | 微雪圆形 Audio Board v1.1，K2 用户键、实时语音、SKU 30499 单屏和触控、RGB 状态灯 |

新圆板长按 K2 约一秒开启或结束对话。待机时停止 ADC 和 I²S 接收，实时语音就绪后才开启收音。断网会关闭会话，重新联网后长按发起新会话。短按预留给拍照，首轮固件中无动作。相机和识图安排在模组到货后的独立联调。

## 构建与安装

在 ESP-IDF 5.5.5 环境下运行。

```bash
bash tools/build-device.sh --board esp32s3-core
bash tools/build-device.sh --board waveshare-audio-v1.1
bash tools/build-device.sh models/hi-pikoo/hi_pikoo.tflite
```

按需要加 `--no-display`、`--no-touch`、`--no-audio`、`--no-wake` 或 `--no-rgb`。关闭屏幕时触控随之裁去。关闭音频时唤醒随之裁去。Audio Board 的屏幕配置为 172×320 JD9853，触控为 AXS5106L，贴合方向可在 USB 切换 0° 和 180°。只连接经过核对的同线序屏幕。

首次安装前，核对实物、选择板型，并给这块板做完整备份。备份含私有数据，请保存到 Git 仓库外。以下用新圆板举例。

```bash
python tools/device.py backup --port "$PORT" --backup "$PRIVATE_BACKUP"
python tools/device.py install --port "$PORT" --board waveshare-audio-v1.1 --backup "$PRIVATE_BACKUP" --dry-run
python tools/device.py install --port "$PORT" --board waveshare-audio-v1.1 --backup "$PRIVATE_BACKUP"
```

裸板启动后可以再用 `tools/device.py configure` 写入私有服务配置。最小版配置可省略 `live`，仍需 Wi-Fi、推理服务，以及实际搜索所需的搜索服务。后续升级时，安装工具还会对照设备报告的板型，沿用相同分区和 NVS。完整恢复用 `tools/device.py restore`。

## USB 验收

使用仓库 USB 控制台，或 `python tools/device.py diagnose --port "$PORT" --command 'status'`。状态包含扩展是否编入、是否启用、驱动是否可用、存储和搜索服务配置，以及累计采样数。SPI 接口只写入面板，屏幕是否实际点亮要看实物。

- `extension wake off`、`extension display off` 等命令立即生效并持久化。也支持 `audio`、`button`、`touch` 和 `rgb`。重启后检查各项开关。
- 发出 `mute`，等状态进入静音，再用 `agent memory {"group":"memory","operation":"add","entry":"台架测试"}` 添加测试记忆。重启后静音，执行 `agent memory {"group":"memory","operation":"list"}` 检查保留。测试后用同一接口删除该条目。
- 静音时用 `agent ask 请搜索一个当前事实并给出来源`，确认同一个设备端工具流程能返回来源。也可关闭搜索服务或断网验证不可用反馈。
- 新圆板用 `display sample` 显示 4:3 样图和圆形标记，验证方向和缩放比例。用 `touch check` 读取下一次触碰的原始坐标。待机比较两次 `status` 的累计采样数，长按对话并再长按或断网，确认收音停止。
- 旧双眼板验证原唤醒词、单按、双按、长按、眨眼及清单、记忆与搜索。新板需独立验证 PCB 修订版、配屏、声音、触控、灯效和断网退出。

台架固件包随 GitHub Actions 提供，附板型、扩展、版本和校验和。固件包中的软件验证与实机验收分别记录。

[微雪 Audio Board v1.1 原理图](https://files.waveshare.com/wiki/ESP32-S3-AUDIO-Board/ESP32-S3-AUDIO-Board_1.1.pdf) · [屏幕规格](https://docs.waveshare.net/1.47inch_Touch_LCD/)
