# 已有设备迁移到 Agent 3.0

[English](migration.md) | **简体中文** · [文档目录](README.zh-CN.md)

请在**首次启动新固件之前**阅读。新设备请用[快速开始](getting-started.zh-CN.md)。已运行 Agent 3.0 时，在继续变更之前保存一份新的备份。

| 标识 | 含义 |
|---|---|
| `PIKOO_EXTENSIONS` 中的 `agent_version: 3` | 设备 Agent 代际 |
| 构建清单中的 `version` 和 `source_commit` | 固件标签和实际提交。多个提交可以共用 `2.0.0`。 |
| `device.json` v1 / 插件 SDK v1 | 私有配置格式 / C++ 源码接口 |
| 家庭快照 v2 | 带稳定 ID 的结构化记忆。旧版读写器只认识 v1。 |

## 1. 保存旧状态

使用匹配旧镜像的工具，关闭串口监视器。记录板型、固件版本和构建身份。支持导出时先导出家庭数据，再在仓库外做经过校验的完整 Flash 备份。两处都用新路径，另存原始私有配置。

```sh
python tools/device.py diagnose --port PORT --command status
python tools/local-agent-usb.py --port PORT export /absolute/private/before-agent3.json
python tools/device.py backup --port PORT --backup /absolute/private/before-agent3-flash
```

家庭导出不含服务凭证。完整备份含凭证，应包含已校验的 16 MiB 镜像和清单。校验失败时停止操作。备份与原设备对应保存。

## 2. 升级应用

使用[匹配新镜像的安装器与产物](getting-started.zh-CN.md)，替换成实际板型及构建目录。以下以圆板为例。第一行预检成功后才执行第二行。

```sh
python tools/device.py upgrade --port PORT --board waveshare-audio-v1.1 --build firmware/build-audio --dry-run
python tools/device.py upgrade --port PORT --board waveshare-audio-v1.1 --build firmware/build-audio
```

预检只检查本地文件，实际写入会检查板型和分区。发现不符先核对原因，再考虑[带备份首装](firmware.zh-CN.md)。同布局升级保留数据分区。**首次启动时**，设备将 v1 文本记忆转为 `source: legacy` 的 `fact` 记录，保留清单、历史与回执，写入另一槽并读回校验后才切换。转换后的完整快照仍须在 48 KiB 内。

## 3. 恢复日常使用前验收

- 在 `status` 确认 Agent 3。静音待机后，在[原始串口](firmware.zh-CN.md)检查 `agent capabilities`、`agent state` 和 `agent memory {"tool":"memory_list"}`。先核对旧记录，再用临时数据[测试持久化](usage.zh-CN.md#尝试本地工具)。
- 配置版本保留 1。核对[时区、增益上限与 USB 覆盖](configuration.zh-CN.md)。记忆使用 `memory_*` 操作。旧 `family_memory` 文本格式仅用于 USB 兼容。临时熄屏与亮度调节分开。
- 圆板上 K1 负责相机，K2 负责对话。历史 2.1.0-rc.1 说明中的 K2 快门流程不适用于当前镜像。[当前操作](audio-board.zh-CN.md)

## 4. 恢复与回退

存储不可用时保留两份备份，先检查版本、容量和报错再写入。导入会**替换**家庭数据。不要把 v2 快照交给仅支持 v1 的固件。需要回到原状态时，使用本板升级前已校验的备份进行[整机恢复](firmware.zh-CN.md)。这会覆盖所有分区，包括升级后的新数据与凭证。请先另存新增数据。恢复后核对旧版本并读回原记录。
