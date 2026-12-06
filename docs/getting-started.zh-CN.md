# 快速开始

[English](getting-started.md) | **简体中文**

## 1. 选择目标板

| 实物 | `--board` 参数 | 默认源码构建目录 |
|---|---|---|
| 微雪非触摸 DualEye 1.28 | `waveshare-dualeye-1.28` | `firmware/build-dualeye` |
| 微雪 Audio Board v1.1 | `waveshare-audio-v1.1` | `firmware/build-audio` |
| 支持原生 USB、无需外设的 ESP32-S3 | `esp32s3-core` | `firmware/build-core` |

使用 16 MiB Flash、8 MiB Octal PSRAM、稳定 USB 供电和可传数据的线，先核对实物型号、PCB 修订版、扬声器和屏幕接线。Audio Board 与最小 Agent 包用于台架验证。[板型与外设](hardware-profiles.zh-CN.md) · [硬件说明](hardware.zh-CN.md)

## 2. 获取匹配的固件与安装器

使用 ESP-IDF 5.5.5，按[板型与外设](hardware-profiles.zh-CN.md)中的命令构建此版本，或从对应提交的 Software checks Actions 运行下载最小 Agent／Audio Board 台架 ZIP。解压后用 `shasum -a 256 -c SHA256SUMS`（macOS）或 `sha256sum -c SHA256SUMS`（Linux）验证文件。用清单中 `source_commit` 对应源码里的安装器，第 5 步将 `--build` 指向解压目录。较早的 [2.0.0 DualEye Release](https://github.com/skiyo/pikoo/releases/tag/v2.0.0) ZIP 自带源码和安装器。下载后先用 Release 提供的校验和验证 ZIP，再校验解压内容。该版本的功能以随包文档为准。

联网任务需要 2.4 GHz Wi-Fi 和支持工具调用的 Responses 或 Chat Completions 推理端点。语音版还需要兼容客户端委派、PCM、转写和 Decisions 的 Live WSS 端点。需要联网检索时配置 Tavily 或 Responses 搜索。地址、模型与凭证要求见[配置参考](configuration.zh-CN.md)。未配置服务时也能验证本地记忆。

## 3. 准备 Python 和私有配置目录

安装 Python 3.11 或更新版本，创建独立环境：

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install pyserial esptool
mkdir -p "$HOME/.config/pikoo"
chmod 700 "$HOME/.config/pikoo"
cp examples/device.example.json "$HOME/.config/pikoo/device.json"
chmod 600 "$HOME/.config/pikoo/device.json"
```

Windows PowerShell 使用 `.venv\Scripts\Activate.ps1` 激活环境，将私有配置放到仓库外的个人目录。串口通常是 `COM3` 这样的名称。源码构建脚本需要 ESP-IDF 支持的 Bash 环境。

在本地编辑 JSON，将所有 `YOUR_...` 占位值和示例域名替换为自己的 Wi-Fi 与服务配置。保留 `version: 1`，初次使用建议 `search.enabled: false`、`network: {}`。对话默认英文；中文用户把 `agent.language` 改为 `zh-CN`。不要将填好密钥的 JSON 粘贴到公开 Issue 或日志中。

最小 Agent 可省略整个 `live` 段。语音板也可以用交互助手创建新配置，目标文件需要尚未存在。

```sh
python tools/configure.py --init "$HOME/.config/pikoo/device.json" --language zh-CN
```

校验配置：

```sh
python tools/configure.py --config "$HOME/.config/pikoo/device.json" --dry-run
```

预期出现 `Configuration is valid`。此步骤仅校验格式和边界，不访问 USB 或服务商，因此不代表密钥、模型权限或网络已经可用。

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

按实物和产物目录替换以下示例。

```sh
BOARD=waveshare-audio-v1.1
BUILD=firmware/build-audio
python tools/device.py install --port PORT --board "$BOARD" --build "$BUILD" \
  --backup "$HOME/.config/pikoo/board-backup" \
  --config "$HOME/.config/pikoo/device.json" --dry-run
python tools/device.py install --port PORT --board "$BOARD" --build "$BUILD" \
  --backup "$HOME/.config/pikoo/board-backup" \
  --config "$HOME/.config/pikoo/device.json"
```

Audio Board 与最小 Agent 可省略 `--config`，先做离线检查。DualEye 首次安装需要配置。试运行只校验本地输入，实际写入前会验证备份与连接的设备一致。保持供电稳定。启动可能短暂重新枚举 USB，必要时重新列出端口。

## 6. 检查首次交互

```sh
python tools/device.py diagnose --port PORT --command status
```

- **DualEye：** 如处于静音，先发 `unmute`，说完整的 **“Hi, Pikoo”** 并等问候。
- **Audio Board：** 配好网络和 Live，如处于静音先发 `unmute`，再长按 K2 约一秒开始，长按一次结束。屏幕、触控和待机采样见[台架检查](hardware-profiles.zh-CN.md)。
- **最小 Agent：** 设备启动后处于静音待机，通过 USB 发送 `agent memory {"group":"memory","operation":"list"}` 读取记忆。按[板型与外设](hardware-profiles.zh-CN.md)添加临时条目并在重启后读回。

更换服务或对话语言，运行 `python tools/device.py configure --port PORT --config /absolute/private/device.json`。升级与恢复见[固件与 USB](firmware.zh-CN.md)，日常交互见[使用指南](usage.zh-CN.md)，配置问题见[故障排查](troubleshooting.zh-CN.md)。
