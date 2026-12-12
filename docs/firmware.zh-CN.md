# 固件安装、升级与 USB 维护

[English](firmware.md) | **简体中文** · [文档目录](README.zh-CN.md)

> **从旧镜像升级时**，请在首次运行 Agent 3.0 前[导出家庭数据并整机备份](migration.zh-CN.md)。第一次读取数据时可能迁移快照格式。

## 选择正确的操作

| 操作 | 写入内容 | 前提 |
|---|---|---|
| `backup` | 电脑上的私有完整 Flash 备份 | 新目录、稳定 USB |
| `install` | 已检查的板级镜像与配置 | 与设备一致的已验证备份、匹配的构建元数据 |
| `upgrade` | 同分区布局的应用镜像 | 设备报告板型及分区表匹配 |
| `configure` | 完整私有配置，然后重启 | 有效私有 JSON |
| 家庭数据 `export` / `import` | 读取 / 替换快照 | 静音待机、私有文件 |
| `forget` | 删除私有配置，包括 Wi-Fi 和插件启动设置 | 操作后重启，家庭数据保留 |
| `restore` | 从备份恢复全部 16 MiB | 同一设备的已验证备份，会覆盖当前数据 |

用[快速开始](getting-started.zh-CN.md)完成首装。维护时用 `device.py upgrade` 替换同分区布局的应用，或用 `configure` 更新私有设置。对照[板型页](hardware-profiles.zh-CN.md)传入板型和产物目录。旧版交互式 `tools/usb-setup.py` 保留 DualEye 默认值。

## 构建产物与分区

使用 ESP-IDF 5.5.5 构建所选[板型](hardware-profiles.zh-CN.md)。镜像及 `flasher_args.json`、`project_description.json`、`pikoo-board.json` 应来自同一次构建。安装工具检查产物板型和布局，应用升级还会核对运行中的固件报告。首次安装会验证备份与连接设备一致，物理板型和修订版仍需实物核对。Release 的独立 BIN 仅包含应用。

| 分区 | 用途 |
|---|---|
| `nvs` | 音量、亮度、方向和扩展开关 |
| `phy_init` | 射频初始化数据 |
| `factory` | 应用，6 MiB，偏移 `0x20000` |
| `model` | 模型资源按需写入，各板型预留 4 MiB |
| `agent_secret` | 可更新的 Wi-Fi 与服务配置 |
| `agent_data` | 清单、显式记忆、上下文和写入回执 |

使用安装器而不是手工猜测偏移。日常配置不需要整片擦除、配置 Flash 加密或烧写 eFuse。

台架包的 `release-manifest.json` 记录源码提交和入包扩展，`pikoo-board.json` 标识板型与 Flash 布局。维护时显式传 `--board` 和 `--build`，并使用清单中对应提交的安装器。运行时接线和插件状态从 `status` 读取。`--dry-run` 校验本机文件、清单和分区；设备身份与实际 Flash 布局在写入时核对。

## 升级和更新配置

升级前先导出重要数据，然后执行：

```sh
python tools/device.py upgrade --port PORT --board waveshare-dualeye-1.28 --build firmware/build-dualeye --dry-run
python tools/device.py upgrade --port PORT --board waveshare-dualeye-1.28 --build firmware/build-dualeye
python tools/device.py configure --port PORT --config /absolute/private/device.json
python tools/device.py diagnose --port PORT --command status
```

按需执行 `configure`。Audio Board 与最小 Agent 请替换为对应的 `--board`，并把 `--build` 指向构建目录或解压后的台架 ZIP。需要恢复语音时发送 `unmute`。同板型应用升级保留服务配置、家庭数据和设备偏好，包括扩展开关。板型或分区不匹配时先核对原因，必要时走完整备份后的首次安装流程。

## 导出与导入数据

```sh
python tools/local-agent-usb.py --port PORT export /absolute/private/family.json
python tools/local-agent-usb.py --port PORT import /absolute/private/family.json
python tools/local-agent-usb.py --port PORT reboot
```

导出要求新文件名，排除服务凭证，但仍包含私有清单、记忆和上下文；设备保持静音。导入是**替换快照**，不是合并。需要保留目标设备数据时，先单独导出。规范化后导入上限为 48 KiB。导入后重启，再读回预期条目确认。

## 删除凭证与恢复设备

```sh
python tools/local-agent-usb.py --port PORT forget
python tools/local-agent-usb.py --port PORT reboot
```

该操作移除私有配置中的 Wi-Fi、服务配置和插件启动设置。家庭数据和 USB 持久覆盖各自保留在原分区。再次使用云端服务前需重新配置。完整同板恢复使用：

```sh
python tools/device.py restore --port PORT --backup /absolute/private/board-backup --dry-run
python tools/device.py restore --port PORT --backup /absolute/private/board-backup
```

恢复会覆盖全部 Flash，包括新增数据和凭证。工具会验证写回内容；如停留在下载模式，完成后复位设备。备份应私密保管，不提供自动家庭数据合并或跨设备整片迁移。

## 诊断命令

### 读取未过滤的 USB 回执

关闭已有监视器，用本地串口终端以 115200 波特率连接，关闭 DTR 与 RTS，使用 LF 换行。下面使用[快速开始](getting-started.zh-CN.md)安装的 pySerial。不要公开原始会话。

```sh
python -m serial.tools.miniterm --dtr 0 --rts 0 --eol LF PORT 115200
```

逐行输入。执行 `mute` 后等待 `status` 显示 `muted=1`、`state=5` 和 `upload=0`。改用其他 USB 工具前按 Ctrl+] 退出 miniterm。

```text
mute
status
agent capabilities
agent state
agent memory {"tool":"memory_list","offset":0}
```

| 输入 | 查看 |
|---|---|
| `status` | `diag: board=` 和 `PIKOO_EXTENSIONS`，含 `agent_version` |
| `agent capabilities` | `PIKOO_DEVICE` 的 `capabilities`、动作与授权信息 |
| `agent state` | `PIKOO_DEVICE` 的当前麦克风、网络及可用读数 |
| `agent memory …` | `PIKOO_AGENT_MEMORY` 中的本地数据或错误 |
| `agent ask …` | 已配置的 LLM 任务返回 `PIKOO_AGENT_REPLY` |

`device.py diagnose` 会过滤掉 `PIKOO_DEVICE`、`PIKOO_SCREEN_TOUCH`、`PIKOO_BUTTON` 和 `PIKOO_RGB`。它独立运行时只等待 `agent ask` 34 秒，天气请求可能更久。随附的 `monitor.py` 也只接受部分命令。以上情况请使用原始串口。[检查设备能力](capabilities.zh-CN.md)

### 日常诊断

用 `status` 查看板型和 `PIKOO_EXTENSIONS`。静音待机时，`agent memory` 走本地存储，`agent ask` 使用配置的推理服务。命令和板型差异见[板型与外设](hardware-profiles.zh-CN.md)。使用原始串口或直接运行诊断前先关闭其他监视器。

诊断时依次核对板型、`drivers`、`interaction_preset`、`display_view`、插件运行状态和服务配置。识别到 USB 数据主机才显示 USB 图标，充电信息来自板载指示灯。 [按状态排查](troubleshooting.zh-CN.md)

`tools/body.py` 通过相同执行器查询和控制身体，命令见[使用指南](usage.zh-CN.md)，参数与回执见[工具契约](family-tools.zh-CN.md)。

`device.py diagnose` 支持 `status`、`wake`、`stop`、`end`、`mute`、`unmute`、`tone`、音量与方向命令。`wake` 可能打开付费服务会话，`tone` 会发声，静默测试不要使用。维护工具使用静音待机并处理 USB 控制线路。重启后端口变化时应重新查询，不要反复向旧名称发送命令。

[故障排查](troubleshooting.zh-CN.md) · [上下文与存储](context-memory.zh-CN.md)
