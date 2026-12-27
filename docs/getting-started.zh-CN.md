# 搭建第一台 Pikoo

[English](getting-started.md) | **简体中文** · [文档目录](README.zh-CN.md)

[圆板免编译安装](quick-install.zh-CN.md) · [备份与恢复](firmware.zh-CN.md)

> **本页适用于新装测试设备。** 安装会写入启动器、分区表和应用。已有 Pikoo 的用户请先[识别布局并备份](storage.zh-CN.md)。普通应用升级无法创建记忆分区。不要在家庭数据的唯一副本上试验。

家长可以先做一次离线实验，再决定是否接入语音或识图服务。还没有板子时，用[扬声器和取景器样例](../examples/README.zh-CN.md)体验模拟回执。以下步骤只用于新装测试板。

**先选一条安装路径。** 圆板预编译包请用[包内工具安装指南](quick-install.zh-CN.md)。从源码编译再继续下文。先确认本机板型，可在真人通话前通过[合成测试](stability.zh-CN.md#sample-check)验证媒体链路。

## 1. 选择目标板

| 第一个实验 | 实物 | `--board` |
|---|---|---|
| [通过 USB 读回一条记忆](local-agent.zh-CN.md) | ESP32-S3 Core 最小板 | `esp32s3-core` |
| [请它眨眨眼](dualeye.zh-CN.md) | 微雪非触控 DualEye 1.28 | `waveshare-dualeye-1.28` |
| [展示物品](camera.zh-CN.md) | 圆板 v1.1、相机与背屏 | `waveshare-audio-v1.1` |

先核对实物型号、PCB 修订版与接线。使用 16 MiB Flash、8 MiB Octal PSRAM、稳定 USB 供电及可传数据的线。对照[板型与外设](hardware-profiles.zh-CN.md)和[硬件说明](hardware.zh-CN.md)。

## 2. 构建固件

适用于新装设备。在 Bash 中激活 ESP-IDF 5.5.5。构建脚本、固件和 USB 工具使用同一份代码。将下方 `BOARD` 改为上表对应的[板型 ID](hardware-profiles.zh-CN.md)。

```sh
git clone https://github.com/skiyo/pikoo.git
cd pikoo
idf.py --version
BOARD=waveshare-audio-v1.1
bash tools/build-device.sh --board "$BOARD"
```

圆板、双眼板、最小板的输出目录依次为 `firmware/build-audio`、`firmware/build-dualeye`、`firmware/build-core`。两块语音板的默认源码构建内置[非商业唤醒模型](../models/hi-pikoo/README.zh-CN.md)。[CI](release.zh-CN.md) 为 Core 与圆板无唤醒版本生成安装包。模型校验失败时，请核对同一检出中的 `SHA256SUMS` 和策略文件。

## 3. 准备私有配置目录

继续使用已激活且含 pySerial、esptool 的 ESP-IDF Python 环境。

```sh
mkdir -p "$HOME/.config/pikoo"
chmod 700 "$HOME/.config/pikoo"
```

**先做离线检查。** 可将 `{"version":1}` 保存为私有的 `device-offline.json`，供安装器使用。DualEye 首装需要传 `--config`，这份最小配置即可。Core 最小板和 Audio Board 首装可以省略配置。

```sh
(set -C; printf '%s\n' '{"version":1}' > "$HOME/.config/pikoo/device-offline.json")
python tools/configure.py --config "$HOME/.config/pikoo/device-offline.json" --dry-run
```

第一条命令会拒绝覆盖已有文件。若文件已存在，先私下核对其内容再使用。第二条命令仅检查格式，不连接 USB。

## 4. 确认 USB 串口并备份

只连接一块板，尽量直连电脑，关闭其他串口监视器，然后列出端口：

```sh
python -m serial.tools.list_ports
```

选取接入开发板后出现的端口。macOS 常见 `/dev/cu.usbmodem...`，Linux 常见 `/dev/ttyACM0`，Windows 常见 `COM3`。将下面所有 `PORT` 替换为实际名称。Linux 如提示访问被拒绝，需要配置串口设备组权限，配置后重新登录。

在仓库外指定一个**尚不存在**的备份目录：

```sh
python tools/device.py backup --port PORT --backup "$HOME/.config/pikoo/board-backup"
```

预期生成经过设备校验的完整 16 MiB Flash 镜像及清单。备份可能包含密钥和个人数据，请私密保存并明确对应哪块物理设备。安装器写入前会核对备份，不要修改文件或使用其他设备的备份。

## 5. 校验并安装

沿用第 2 步的 `BOARD`，选对应的 `BUILD` 目录，并把 `PORT` 换为设备串口。示例使用圆板。

```sh
# 圆板示例
BUILD=firmware/build-audio
CONFIG="$HOME/.config/pikoo/device-offline.json"

python tools/device.py install --port PORT --board "$BOARD" --build "$BUILD" \
  --backup "$HOME/.config/pikoo/board-backup" --config "$CONFIG" --dry-run
```

**本地预检通过后再写入。** 下一条命令写入启动器、分区表、应用和私有配置。核对端口和这块板的备份，任一不符就停止。

```sh
python tools/device.py install --port PORT --board "$BOARD" --build "$BUILD" \
  --backup "$HOME/.config/pikoo/board-backup" --config "$CONFIG"
```

预检只检查本地输入，实际写入时还会核对连接的设备和备份。发现不匹配请停止操作。首次启动后用 `status` 核对板型和 `agent_version` 3。

## 6. 离线验证 Agent 3.0

关闭其他串口监视器，执行 `python tools/device.py diagnose --port PORT --command status`。核对板型以及 `PIKOO_EXTENSIONS` 里的 `"agent_version":3`。缺少此字段时先[检查镜像与 USB 输出](troubleshooting.zh-CN.md)。

在任一板型上[保存、重启、读回并删除测试记录](usage.zh-CN.md#尝试本地工具)。重启后查到原 ID 对应的内容，才说明写入已持久化。

### 完成离线记忆后再配置联网

任选一种方式创建私有 `device.json`。可以复制[公开示例](../examples/device.example.json)并替换地址、模型和凭证，或运行配置助手创建一个新文件。省略暂时不用的服务段。

```sh
python tools/configure.py --init "$HOME/.config/pikoo/device.json" --language zh-CN
python tools/configure.py --config "$HOME/.config/pikoo/device.json" --dry-run
```

`--init` 的目标路径须尚不存在；复制示例时从第二条验证命令开始。语音配置 Live，文本任务配置 LLM，联网搜索另外配置 Search。 [配置参考](configuration.zh-CN.md)

如需联网，再运行 `python tools/device.py configure --port PORT --config /absolute/private/device.json` 写入完整私有配置并重启。确认 Wi-Fi 已连接、设备时间有效，且任务所需服务已配置。Core 最小板联网需先按[板型页](hardware-profiles.zh-CN.md#选择构建)选用带 Wi-Fi 的构建。

- **DualEye 语音**使用 `unmute` 解除静音后，说完整的 **“Hi, Pikoo”**。
- **圆板。** 上电进入待机。[配置 Live](configuration.zh-CN.md) 后，把镜头对准适合分享的物品。长按 K1 一秒拨号。语音和画面可能发给服务商并计费。听完接通音即可说话，再长按 K1 挂断。
- **USB 文本与搜索**保持静音待机，先配置 LLM。需要搜索时再配置 Search，并按[使用指南](usage.zh-CN.md#时间天气和搜索)检查返回的来源。

升级和恢复见[固件与 USB](firmware.zh-CN.md)。首轮检查失败时从[故障排查](troubleshooting.zh-CN.md)的 `status` 开始。

## 第一次和孩子一起用

教家人使用[双眼板](dualeye.zh-CN.md)的 BOOT 或[圆板](audio-board.zh-CN.md)的 USB `mute` 静音。分别核对镜头和收音标志。
