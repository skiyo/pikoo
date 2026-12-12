# 🐱 Hi Pikoo · 硬件 AI Agent

[English](README.md) | **简体中文**

Pikoo 是运行在 ESP32-S3 上的硬件 Agent。所有板型共用会话、板载记忆、工具调度和 Live、LLM、Search 接口。每个固件用一份板型 JSON 选择驱动、接线和交互。最小 Agent 只接 USB 就能使用本地记忆。

- **第一次安装** [选板、下载和备份](docs/getting-started.zh-CN.md) → [验证离线记忆](docs/usage.zh-CN.md#尝试本地工具)
- **使用或维护设备** [日常操作](docs/usage.zh-CN.md) · [固件升级和数据备份](docs/firmware.zh-CN.md)
- **接入新板或驱动** [添加板型 JSON](docs/development.zh-CN.md#添加或修改板型) · [插件 SDK](docs/plugin-sdk.zh-CN.md) · [全部文档](docs/README.zh-CN.md)

![Pikoo 双眼板外壳概念](docs/images/pikoo-enclosure.webp)

## 选择板型

| 板型 | 交互方式 |
|---|---|
| DualEye 1.28 | 本地 “Hi, Pikoo” 唤醒、BOOT 键、双眼表情 |
| Audio Board v1.1 | 拨杆开机问候，待机本地唤醒，K2 对话，K1 拍照，支持 SKU 30499 屏幕、触控检查、RGB 状态灯和可选 microSD |
| 最小 Agent | 具备原生 USB、16 MiB Flash 和 8 MiB Octal PSRAM 的 ESP32-S3，通过 USB 输入文本和验证本地记忆 |

所有板型都内置持久记忆和搜索。启用联网搜索需要配置服务。设备按实际启用且就绪的驱动提供身体工具。将 `agent.language` 设为 `zh-CN` 可用中文对话，DualEye 仍使用英文唤醒词。

## 安装与使用

按[快速开始](docs/getting-started.zh-CN.md)选择同一提交的固件和安装器，备份、预检并安装。首次验收可先用 USB 写入、重启读回和删除一条临时记忆。完成后按需配置 Wi-Fi、语音或搜索服务。

三种板型均有独立的 GitHub Actions 台架 ZIP。`1701f4b` 已通过模拟器、固件构建和产物校验，同提交镜像的实机验收待完成。已发布的 2.0.0 对应早期 DualEye 基线。圆板的 OV5640 交互见[摄像头操作](docs/usage.zh-CN.md#摄像头)。 [验证与发布](docs/release.zh-CN.md#实机与构建记录)

## 架构与扩展

ESP32-S3 平台提供启动、任务、USB、存储和共享总线。Agent 通过能力调用插件，例如用 `volume` 调节输出增益。驱动实现具体芯片，例如 ES8311 播放或 ES7210 录音。板型 JSON 将驱动接到逻辑角色和交互预设。 [架构与调用流程](docs/architecture.zh-CN.md) · [工具契约](docs/family-tools.zh-CN.md)

| 目录 | 内容 |
|---|---|
| `firmware/core` | 共享 C++ 会话、配置、工具和适配器 |
| `firmware/plugins` | 按能力组织的插件、按芯片或总线实现的驱动及交互预设 |
| `firmware/boards` | 板型 JSON、总线与引脚声明、逻辑角色和默认扩展 |
| `firmware/platform/esp32` | ESP-IDF 启动、任务、USB、传输、存储与总线资源 |
| `sdk/plugin` | 公共 C++ 插件接口与注册 API |
| `firmware/simulator` | C++ 交互与假驱动验证、双眼浏览器预览 |
| `tools` | 构建、USB 设置、验证和打包 |
| `models/hi-pikoo` | TFLite 权重、checkpoint、策略和模型文档 |
| `training` | 训练与评估工具 |
| `hardware/enclosure` | DualEye 外壳 STL 和双语离线装配指南 |

## 下载、隐私与许可

[12 月 11 日唤醒候选模型](models/hi-pikoo-20261211/MODEL_CARD.zh-CN.md)提供圆板非商业试验构建命令和静默回归结果。

已发布的 DualEye Release 提供固件和模型 ZIP、应用 BIN、清单及 SHA256SUMS。三种板型的台架 ZIP 随对应 GitHub Actions 运行提供。获准分发的 Hi Pikoo 唤醒模型随 Git 仓库提供，详见[模型说明](models/hi-pikoo/README.zh-CN.md)。

DualEye 和 Audio Board 的待机音频只用于本地唤醒。活动会话的语音和网络任务数据交给配置的服务商。应妥善保管私有 NVS 和导出文件。见[安全与隐私](SECURITY.zh-CN.md)。

原创源码、文档和 Pikoo 原创图形采用 **Apache-2.0**；唤醒权重及包含权重的固件另受**非商业模型条款**和第三方限制约束。再分发时保留声明和署名。

[LICENSE](LICENSE) · [NOTICE](NOTICE) · [模型条款](models/hi-pikoo/LICENSE.md) · [第三方来源](THIRD_PARTY.zh-CN.md) · [贡献指南](CONTRIBUTING.zh-CN.md)
