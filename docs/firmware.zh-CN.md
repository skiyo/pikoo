# 固件安装、升级与 USB 维护

[English](firmware.md) | **简体中文** · [文档目录](README.zh-CN.md)

[圆板免编译安装](quick-install.zh-CN.md)

[圆板故障追踪与实机验收](stability.zh-CN.md)

当前圆板版本在已有布局 2 的设备上可以只升级应用。先做新备份，使用包内配套工具。重启后核对镜像摘要、固件版本和待机下的[本地回环](stability.zh-CN.md#sample-check)。任一步失败都应保留备份，不要直接覆盖尚未核实的配置。

## 先确定要改什么

- **加驱动、改 Skill 或更换板型**　按对应的[板型配置](hardware-profiles.zh-CN.md)重新构建。插件和 Skill 编入固件。换板时走[首装流程](getting-started.zh-CN.md)。
- **选择服务或设置音量上限**　用 USB 更新整份[私有配置](configuration.zh-CN.md)。
- **检查已安装的能力**　在静音待机时读取 `agent capabilities` 和 `agent state`。排查硬件缺失前，先对照[最小板构建](local-agent.zh-CN.md)了解基础能力。

> **按现有布局选路径。** 新设备用安装流程。同一布局仅升级应用。旧布局先做[迁移预检](storage.zh-CN.md)。SQLite 采用结构 v4。升级前分别备份当前数据库与卡片。原生导出使用 `PIKOO4`，家庭恢复支持 `PIKOO3` 和 `PIKOO4`，只有旧格式导入使用 `version: 2` 的 JSON。存储异常时保留原始 Flash。[USB 命令表](usb.zh-CN.md)

## 选择正确的操作

| 操作 | 写入内容 | 前提 |
|---|---|---|
| `backup` | 电脑上的私有完整 Flash 备份 | 新目录、稳定 USB |
| `install` | 已检查的板级镜像与配置 | 与设备一致的已验证备份、匹配的构建元数据 |
| `migrate-layout` | 新分区表与应用 | 旧 Pikoo 布局和新建的完整备份，详见[任务记忆和本机文件](storage.zh-CN.md) |
| `upgrade` | 同分区布局的应用镜像 | 设备报告板型及分区表匹配 |
| `configure` | 完整私有配置，然后重启 | 有效私有 JSON |
| 家庭 `export` 或 `export --legacy` | 新建原生或可兼容的旧版私有文件 | 静音维护，禁止覆盖已有备份 |
| 家庭 `restore` 或 `import` | 分别用原生备份或 v2 JSON 替换可用库 | 事先备份，完成后重启核对 |
| `forget` | 删除私有配置，包括 Wi-Fi 和插件启动设置 | 操作后重启，家庭数据保留 |
| `restore` | 从备份恢复全部 16 MiB | 同一设备的已验证备份，会覆盖当前数据 |

首次安装见[快速开始](getting-started.zh-CN.md)。`upgrade` 仅用于板型、分区和数据格式都相同的重新构建，私有配置请用 `configure`。

## 构建产物与分区

使用 ESP-IDF 5.5.5 构建所选[板型](hardware-profiles.zh-CN.md)。镜像及 `flasher_args.json`、`project_description.json`、`pikoo-board.json` 应来自同一次构建。安装工具检查产物板型和布局，应用升级还会核对运行中的固件报告。首次安装会验证备份与连接设备一致，物理板型和修订版仍需实物核对。

圆板视频版更新默认配置后，建议在新构建目录编译。已有 `sdkconfig` 可能保留旧值。核对 `CONFIG_SPIRAM_FETCH_INSTRUCTIONS=y` 和 `CONFIG_LWIP_UDP_RECVMBOX_SIZE=16`。启动时把指令段复制到八线 PSRAM，当前构建约占 3 MiB，减少同时处理音频、JPEG 解码、视频编码和写卡时对 Flash 取指的竞争。只读资源仍留在 Flash。扩大的 UDP 接收队列供本地双端回环应对突发分包。线上 Live 仍沿用原有 TCP 代理。

| 分区 | 用途 |
|---|---|
| `nvs` | 音量、亮度、方向和扩展开关 |
| `phy_init` | 射频初始化数据 |
| `factory` | 应用，6 MiB，偏移 `0x20000` |
| `model` | 模型资源按需写入，各板型预留 4 MiB |
| `agent_secret` | 可更新的 Wi-Fi 与服务配置 |
| `agent_data` | 256 KiB，只读迁移来源 |
| `agent_memory` | 2 MiB，SQLite 记忆、经历、清单及回执 |

使用安装器而不是手工猜测偏移。日常配置不需要整片擦除、配置 Flash 加密或烧写 eFuse。

通过 `pikoo-board.json` 和 `status` 核对板型与插件。[Core 与无唤醒圆板 ZIP](release.zh-CN.md) 还提供源码提交和校验和。预检只检查本地文件。

## 升级和更新配置

先导出家庭数据，再在本地预检中核对板型和**同一布局**。

```sh
python tools/device.py upgrade --port PORT --board waveshare-dualeye-1.28 --build firmware/build-dualeye --dry-run
```

**下一条会写入应用。** 构建与运行设备匹配后才继续。复位会中断通话。

```sh
python tools/device.py upgrade --port PORT --board waveshare-dualeye-1.28 --build firmware/build-dualeye
```

**仅在需要更换配置时执行。** 此操作替换私有配置并重启，可能启用付费在线服务。先保留私有副本。保留现有设置时跳过这一步。

```sh
python tools/device.py configure --port PORT --config /absolute/private/device.json
```

重启后重新确认串口，再读取当前状态。

```sh
python tools/device.py diagnose --port PORT --command status
```

按需执行 `configure`，请将 `--board` 和 `--build` 换成所选板型和对应的本地构建目录。同板型应用更新保留服务配置、家庭数据和设备偏好。需要恢复语音时发送 `unmute`。

## 导出与恢复数据

导出要求私有的新文件名，完成后设备保持静音。恢复会替换当前数据库，操作前另行备份。具体步骤见[任务记忆和本机文件](storage.zh-CN.md)。

## 删除凭证与恢复设备

**仅在需要删除凭证时执行。** 先私下备份 Wi-Fi 与服务配置。删除后须重新配置才能联网使用这些服务。

```sh
python tools/local-agent-usb.py --port PORT forget
python tools/local-agent-usb.py --port PORT reboot
```

该操作移除私有配置中的 Wi-Fi、服务配置和插件启动设置。家庭数据和 USB 持久覆盖各自保留在原分区。再次使用云端服务前需重新配置。整机恢复前，先在本地检查本机镜像。

```sh
python tools/device.py restore --port PORT --backup /absolute/private/board-backup --dry-run
```

**此操作覆盖全部 16 MiB，包括凭证和家庭数据。** 备份后的改动会丢失，已删记录可能重新出现。只使用这台设备经过校验的镜像。

```sh
python tools/device.py restore --port PORT --backup /absolute/private/board-backup
```

向可启动的设备恢复旧镜像前，请先导出最新家庭数据并保持静音。工具会检查数据库，存在新版照片关联时阻止直接降级。只有无法启动的设备才使用 ROM 整机恢复，此时无法查询关联状态。

若仍处于下载模式，请复位。启用服务前先核对启动结果和存储布局。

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

`device.py diagnose` 和 `monitor.py` 会显示设备、按键、触摸、灯环、身体控制和 Agent 回执。独立运行 `agent ask` 最多等待 80 秒，包含联网时间。如已有注册的监视器，请在该窗口查看回执。排队成功不表示指令已经执行。

### 日常诊断

用 `status` 查看板型和 `PIKOO_EXTENSIONS`。静音待机时，`agent memory` 走本地存储，`agent ask` 使用配置的推理服务。命令和板型差异见[板型与外设](hardware-profiles.zh-CN.md)。使用原始串口或直接运行诊断前先关闭其他监视器。

诊断时依次核对板型、`drivers`、`interaction_preset`、`display_view`、插件运行状态和服务配置。识别到 USB 数据主机才显示 USB 图标，充电信息来自板载指示灯。 [按状态排查](troubleshooting.zh-CN.md)

`tools/body.py` 通过相同执行器查询和控制身体，命令见[使用指南](usage.zh-CN.md)，参数与回执见[工具契约](family-tools.zh-CN.md)。

`device.py diagnose` 支持 `status`、`session trace`、`wake test on`、`wake test off`、`wake`、`stop`、`end`、`mute`、`unmute`、`tone`、音量与方向命令。`wake` 可能打开付费服务会话，`tone` 会发声，静默测试不要使用。维护工具使用静音待机并处理 USB 控制线路。重启后端口变化时应重新查询，不要反复向旧名称发送命令。

[故障排查](troubleshooting.zh-CN.md) · [上下文与存储](context-memory.zh-CN.md)
