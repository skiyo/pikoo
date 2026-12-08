# 快速开始

[English](getting-started.md) | **简体中文**

## 1. 选择目标板

| 实物 | `--board` |
|---|---|
| ESP32-S3 最小 Agent | `esp32s3-core` |
| 微雪非触控 DualEye 1.28 | `waveshare-dualeye-1.28` |
| 微雪圆形 Audio Board v1.1 | `waveshare-audio-v1.1` |

先核对实物型号、PCB 修订版与接线。使用 16 MiB Flash、8 MiB Octal PSRAM、稳定 USB 供电及可传数据的线。对照[板型与外设](hardware-profiles.zh-CN.md)和[硬件说明](hardware.zh-CN.md)。

## 2. 获取匹配的固件与安装器

从[板型页](hardware-profiles.zh-CN.md#选择构建)选择 ESP-IDF 5.5.5 构建命令，或从对应提交的 Software checks 下载最小 Agent／Audio Board 台架 ZIP。使用匹配下载包 `source_commit` 的安装器。macOS 用 `shasum -a 256 -c SHA256SUMS`，Linux 用 `sha256sum -c SHA256SUMS` 校验解压内容。

[已发布的 2.0.0 DualEye 包](https://github.com/skiyo/pikoo/releases/tag/v2.0.0)对应当时的源码与安装器。先校验下载归档，再校验解压内容，按随包文档操作。

## 3. 准备 Python 和私有配置目录

使用 Python 3.11 或更新版本。以下示例用 Bash。

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install pyserial esptool
mkdir -p "$HOME/.config/pikoo"
chmod 700 "$HOME/.config/pikoo"
```

Windows 可在 PowerShell 用 `.venv\Scripts\Activate.ps1` 启用环境，手动创建仓库外的私有配置。把后续命令中的变量换成带引号的实际路径。构建命令使用 ESP-IDF 支持的 Bash 环境。

**先做离线检查。** 可将 `{"version":1}` 保存为私有的 `device-offline.json`，供安装器使用。DualEye 首装需要传 `--config`，这份最小配置即可。最小 Agent 和 Audio Board 首装可以省略配置。

**准备联网后，再任选一种方式创建另一份私有 `device.json`。**

- 复制 [device.example.json](../examples/device.example.json)，替换示例地址、模型和 `YOUR_...` 占位符。省略不用的服务段。
- 或运行下列命令，让助手在指定位置创建新文件。该路径需要尚不存在。

```sh
python tools/configure.py --init "$HOME/.config/pikoo/device.json" --language zh-CN
```

安装或配置前，用 `python tools/configure.py --config /absolute/private/device.json --dry-run` 校验你选定的文件。该命令只校验结构和限制。中文对话使用 `agent.language: zh-CN`。字段及服务要求见[配置参考](configuration.zh-CN.md)。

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

把 `PORT` 换成实际端口，把 `BOARD` 和 `BUILD` 换成[板型页](hardware-profiles.zh-CN.md#选择构建)给出的组合。下面以 Audio Board 为例，配置文件采用第 3 步创建的最小离线 JSON。

```sh
BOARD=waveshare-audio-v1.1
BUILD=firmware/build-audio
CONFIG="$HOME/.config/pikoo/device-offline.json"

python tools/device.py install --port PORT --board "$BOARD" --build "$BUILD" \
  --backup "$HOME/.config/pikoo/board-backup" --config "$CONFIG" --dry-run
python tools/device.py install --port PORT --board "$BOARD" --build "$BUILD" \
  --backup "$HOME/.config/pikoo/board-backup" --config "$CONFIG"
```

使用台架 ZIP 时，把 `BUILD` 指向解压目录。对 Audio Board 或最小 Agent，未创建离线配置时可从两条命令移除 `--config "$CONFIG"`。试运行检查本地输入。实际写入前安装器会核对连接设备与完整备份。保持供电稳定，重启后如遇端口变化请重新列出。

## 6. 检查首次交互

先运行 `python tools/device.py diagnose --port PORT --command status`，核对板型与插件状态。然后按[离线记忆示例](usage.zh-CN.md#尝试本地工具)完成写入一条临时记忆、重启读回和删除。所有板型都支持这一流程。

如需联网，再运行 `python tools/device.py configure --port PORT --config /absolute/private/device.json` 写入完整私有配置并重启。确认 Wi-Fi 已连接、设备时间有效，且任务所需服务已配置。最小 Agent 联网需先按[板型页](hardware-profiles.zh-CN.md#选择构建)选用带 Wi-Fi 的构建。

- **DualEye 语音**使用 `unmute` 解除静音后，说完整的 **“Hi, Pikoo”**。
- **圆板语音**电池供电时拨到 ON，等本地问候播完、Live 就绪后说话。待机时喊「Hi, Pikoo」。若手动静音，先通过 USB 发送 `unmute`。
- **USB 文本与搜索**保持静音待机，先配置 LLM。需要搜索时再配置 Search，并按[使用指南](usage.zh-CN.md#尝试本地工具)检查返回的来源。

升级和恢复见[固件与 USB](firmware.zh-CN.md)。首轮检查失败时从[故障排查](troubleshooting.zh-CN.md)的 `status` 开始。
