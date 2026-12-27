# ESP32-S3 Core 最小板 · 从 USB 开始

[English](local-agent.md) | **简体中文** · [文档目录](README.zh-CN.md)

**不接语音也能验证存储。** 最小板运行同一套 Agent 和 SQLite。先在静音维护状态查询 `memory status` 和 `memory check`。数据库正常时 JSON 包含 `backend=sqlite` 和 `ok=true`。写入测试记录并重启后核对条数，无需存储卡或模型密钥。存储不可用时参考[恢复指南](storage.zh-CN.md)。

[`esp32s3-core` 板型](../firmware/boards/esp32s3-core.json)与两块语音板共用 [Agent Core](../firmware/core/README.zh-CN.md)。只用一根 USB 数据线就能测试设备状态和记忆持久化。默认构建不启用外设，不带唤醒模型和网络连接。

## 不接在线服务，读取设备能力

准备带 16 MiB Flash、8 MiB Octal PSRAM 和原生 USB 的 ESP32-S3。按[首次安装](getting-started.zh-CN.md)选择 `BOARD=esp32s3-core`，或先核对 [Core CI 包](release.zh-CN.md)对应的源码。关闭其他串口监视器，替换下方的 `PORT`。

```sh
python tools/device.py diagnose --port PORT --command mute
python tools/device.py diagnose --port PORT --command status
python tools/device.py diagnose --port PORT --command 'agent capabilities'
python tools/device.py diagnose --port PORT --command 'agent state'
```

1. 等待设备进入静音待机。用 `status` 核对板型 ID 和 Agent 版本。
2. 对比两条 `PIKOO_DEVICE` 回执。能力快照列出动作和依赖，状态回执显示当前读数。最小板没有音频和显示控制，属于正常现象。
3. [保存一条临时事实](usage.zh-CN.md#尝试本地工具)，重启后按 ID 找到它，再移除。直接记忆命令只访问本地存储，无需模型。

看不到回执时，检查[原始串口](firmware.zh-CN.md)和[存储状态](troubleshooting.zh-CN.md)。遇到存储错误先停止写入。

最小板可验证共用 Agent 和存储。没有语音板时，可在电脑上运行[主机测试](development.zh-CN.md)，覆盖画面取样和分包。真实服务回执需要已配置的圆板视频会话。

## 加入文本推理

想试联网提问时，在已激活的 ESP-IDF 环境中构建带网络的版本。用独立输出目录与默认最小板镜像分开。

```sh
PIKOO_BUILD_DIR=build-core-wifi bash tools/build-device.sh --board esp32s3-core --wifi
```

从 `firmware/build-core-wifi` [安装对应构建](firmware.zh-CN.md)，再[配置 Wi-Fi、LLM 和可选的 Search](configuration.zh-CN.md)。校时后，在静音待机时通过原始串口发送 `agent ask 今天星期几？`，应看到 `PIKOO_AGENT_REPLY`。文本任务会把输入发给所选的服务。

需要麦克风或相机时可以选择[语音板](hardware-profiles.zh-CN.md)。要适配新外设，请从[插件 SDK](plugin-sdk.zh-CN.md)开始。
