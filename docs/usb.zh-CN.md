# USB 命令参考

[English](usb.md) · **简体中文** · [文档目录](README.zh-CN.md) · [固件维护](firmware.zh-CN.md) · [数据去向](../SECURITY.zh-CN.md)

在仓库根目录执行，把 `PORT` 换成对应板型的数据端口。一个端口只交给一个监视器。已有项目监视器时命令会排队，需要在监视器里查看实际回执。发送成功无法证明命令已生效。

```sh
python -m serial.tools.list_ports
python tools/device.py diagnose --port PORT --command status
python tools/device.py diagnose --port PORT --command 'session trace'
```

把最多 511 个 UTF-8 字节的单行命令传给 `--command`，或在[原始串口](firmware.zh-CN.md)逐行输入。长传输使用专用工具。下方回执均为虚构节选。请保护日志、标识、标题和正文。

**静音维护**指先发送 `mute`，这会结束语音并清理工作上下文。等 `status` 显示 `muted=1`、`state=5` 和 `upload=0`。表中标明在线服务的操作会联网，其他操作在本地完成。未收到回执可能是设备正忙、插件禁用、未编入或状态不符。重试写入前先检查状态。

## 状态与语音

**语音连接和在线文本请求可能外发数据并产生费用。** 隔离实验请使用本地唤醒测试。`tone` 会发声，采样可能包含私人音频。

| 命令 | 板型和前提 | 影响、回执和判断 |
|---|---|---|
| `status` | 全部 | 读取 `diag: board=…` 和 `PIKOO_EXTENSIONS`，核对启动、触发源和首个错误。 |
| `session trace` | 全部，重点是圆板 | 读取本次启动最近 64 条事件，结合启动与会话 ID。 |
| `agent capabilities` · `agent state` | 全部，静音维护 | 查看 `PIKOO_DEVICE`，比较已声明动作与当前就绪状态。 |
| `mute` · `unmute` | 全部可静音，已配置语音板可解除 | 停采或恢复本地收听。操作后核实 `muted`。 |
| `wake` · `stop` · `end` | 语音板 | 请求 Live 连接、打断当前输出或结束并清空上下文。检查 `state` 和 `upload`。 |
| `wake test on` · `wake test off` | 已启用唤醒，静音维护，网络空闲 | 先开启再解除静音，确认 `wake_test=1`。按[测试步骤](stability.zh-CN.md)在五分钟到期前退出。 |
| `wake trace` · `wake capture` | 未静音待机，唤醒已启用 | 敏感的检测器诊断，私下使用[唤醒测试工具](../models/hi-pikoo/README.zh-CN.md)。 |
| `agent ask TEXT` | 全部，静音维护，编入 Wi-Fi 且配置 LLM | 在线请求，可能调用已授权的工具并写入。等 `PIKOO_AGENT_REPLY`。USB 文本不会自动保存作品。 |

```text
diag: board=waveshare-audio-v1.1 ... state=5 ... muted=1 upload=0
PIKOO_SESSION {"boot":17,"session":3,"ms":82130,"event":"K2","value":140}
```

## 记忆和文件

**更改记录前先备份。** USB 删除会直接作用于传入的 ID。本地维护有直接操作权限，语音确认规则无法保护开放的串口。持卡人可以读取卡片。

| 命令 | 板型和前提 | 影响、回执和判断 |
|---|---|---|
| `memory status` · `memory check` | 全部，静音维护 | 查看计数或做 SQLite 快速检查。遇到 `storage_failed` 保留原镜像。 |
| `memory list 0` · `memory tasks 0` · `memory episodes 0` | 全部，静音维护 | 分别读取显式记录、精简进度索引或完整经历。偏移 0、5、10… 每次最多五条。 |
| `memory search TERM` | 全部，静音维护 | 检索显式记忆与经历，检查 `entries`、`episodes` 和 ID。 |
| `memory auto on` · `memory auto off` | 全部，静音维护 | 持久修改自动整理开关，检查 `auto`。已有记录保留。启用后符合条件的对话可能额外调用 LLM。 |
| `memory forget ID` | 全部，静音维护 | 删除已核对的记录及其关联固定项。检查 `saved` 后再检索。 |
| `agent memory JSON` | 全部，静音维护 | 调用[本地记忆工具](usage.zh-CN.md)，是否写入取决于具体动作。检查 `PIKOO_AGENT_MEMORY`。 |
| `files status` | 编入 SD 的圆板 | 查看挂载、授权、容量和最近操作。仅 `mounted` 无法证明保存成功。 |
| `files enable` · `files off` | 圆板，静音维护 | 持久授权或撤销，先检查 `ok`，再看 `ready`。保留原有文件。 |
| `files list 0` · `files list photos 0` | 圆板，静音维护，已授权卡 | 按偏移查看作品或照片索引。遇到 `unavailable` 检查[卡状态](files.zh-CN.md)。 |

按 `memory status`、`memory check`、`files status` 顺序摘录，检查通过也无法证明每段经历都能按预期召回。

```text
PIKOO_AGENT_MEMORY {"backend":"sqlite","ok":true,"bytes":86016,"capacity":1572864,"explicit":2,"episodes":1,"auto":true,"busy":false,"requests":0,"summary_errors":0,"save_errors":0}
PIKOO_AGENT_MEMORY {"backend":"sqlite","ok":true}
PIKOO_FILES {"mounted":1,"ready":1,"allowed":1,"bytes":8000000000,"free":7000000000,"error":0,"operation":"none"}
```

## 本机设置与测试

**音量、方向和插件覆盖可能跨重启保留。** 先记下原值，核对当前构建支持的能力。这些控制无需服务商。

| 命令 | 适用条件 | 如何验证 |
|---|---|---|
| `extension ID on` · `extension ID off` · `extension ID default` | 全部，静音维护，仅限已编入且可切换的插件 | 读 `PIKOO_EXTENSIONS`。default 移除覆盖，实际可用性还取决于硬件和依赖。 |
| `volume -24` · `volume low` · `volume normal` · `volume higher` · `volume louder` · `volume full` | 语音板，已启用音量控制，数字范围 −50…0 dB | 从低音量开始。核对实际 `gain_db`、`at_limit` 和 `saved`。 |
| `tx hold` | 语音板上传期间，仅限故障测试 | 当前连接继续计费。暂停发送任务 1500 ms，可能导致掉音。核对 `tx_holds`。 |
| `tone` | 音频就绪的空闲语音板，间隔超过 5 秒 | 本地发声，无声时检查扬声器状态。 |
| `rotate 90` · `rotate 270` · `rotate 0` · `rotate 180` | 两种屏幕均支持 90/270，仅圆板支持 0/180 | 重启后核对方向和触控映射。 |
| `button check` · `button check off` | 圆板待机 | 临时按键测试。检查 `PIKOO_BUTTON check=armed duration_ms=15000`。 |
| `display sample` · `display review` · `touch check` | 圆板对应模块就绪 | 检查画面和 `PIKOO_TOUCH` 坐标，测试不能授权发送照片。 |
| `rgb status` · `rgb test colors` · `rgb test off` | 圆板，空闲时测试 | 查看 `PIKOO_RGB` 和灯环。[其他灯效](audio-board.zh-CN.md)。 |
| `eyes freeze` · `eyes resume` | 双眼板 | 观察眼睛动画暂停和恢复。 |

结构化动作使用 [body.py](usage.zh-CN.md) 和[工具参考](family-tools.zh-CN.md)。串口命令不能替代照片上传、作品朗读或文件删除的实体确认。

## 三块板通用的电脑维护工具

**先核对目标板、导出和私有备份。** 安装或恢复可能覆盖数据，重启后网络配置可能重新生效。关闭串口监视器。以下大写参数为占位符。固件预检在电脑本地执行。家庭传输工具自动请求静音维护，没有预检开关。

[device.py](../tools/device.py) · `python tools/device.py ACTION --port PORT`

| ACTION 与参数 | 影响和核对方式 |
|---|---|
| `backup --backup NEW_DIR` | 读取并验证整片 Flash，镜像与清单一同保密。 |
| `install --board BOARD --build DIR --backup VERIFIED_DIR` | 首装写启动器、分区表和应用，核对已验证的设备。`--config` 要求见[首装](getting-started.zh-CN.md)。 |
| `upgrade --board BOARD --build DIR` | 仅限同布局。重启核对版本和存储。 |
| `migrate-layout --board BOARD --build DIR --backup NEW_DIR --dry-run` | 仅检查本地构建。写入前须满足[迁移条件](storage.zh-CN.md)。 |
| `configure --config JSON --agent-file MARKDOWN` | 替换完整私有配置并重启。Markdown 参数可选。检查服务就绪状态，避免输出凭证。 |
| `restore --backup VERIFIED_DIR` | 覆盖同一设备的全部 16 MiB。可能丢失之后的数据并恢复旧记录。核对镜像验证结果。 |
| `diagnose --command LINE` | 影响取决于传入命令。先查 `status`。 |

[local-agent-usb.py](../tools/local-agent-usb.py) · `python tools/local-agent-usb.py --port PORT OPERATION`

| OPERATION 与参数 | 影响和核对方式 |
|---|---|
| `export NEW_FILE` · `export NEW_FILE --legacy` | 写入私有原生备份或兼容 v2 导出。使用新路径。无法兼容时保留原生副本。 |
| `restore FILE` | 校验原生备份，替换可用数据库并重启。核对条数与 `memory check`。 |
| `import FILE` · `recover FILE` | 用旧 v2 数据替换可用数据库并重启。无法修复挂载失败的库。若拒绝，保留设备镜像。 |
| `provision --config JSON` · `forget` | 替换或删除服务配置，保留家庭记录。核对接受结果并重启生效。 |
| `reboot` | 丢弃临时上下文。重启后重新检查端口。 |

[配置](configuration.zh-CN.md) · [备份格式](storage.zh-CN.md) · [故障排查](troubleshooting.zh-CN.md)
