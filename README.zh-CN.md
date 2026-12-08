# 🐱 Hi Pikoo · 硬件 AI Agent

[English](README.md) | **简体中文**

Pikoo 是运行在 ESP32-S3 上的硬件 Agent。三种板型共用会话、记忆、工具执行以及 Live、LLM 和 Search 接口。板型适配描述外设怎么接，硬件插件提供音频、显示、Wi-Fi 等能力。最小 Agent 可以通过 USB 验证板载记忆。

[快速开始](docs/getting-started.zh-CN.md) · [板型与外设](docs/hardware-profiles.zh-CN.md) · [使用指南](docs/usage.zh-CN.md) · [全部文档](docs/README.zh-CN.md)

![Pikoo 双眼板外壳概念](docs/images/pikoo-enclosure.webp)

## 选择板型

| 板型 | 交互方式 |
|---|---|
| DualEye 1.28 | 本地 “Hi, Pikoo” 唤醒、BOOT 键、双眼表情 |
| Audio Board v1.1 | 拨杆开机问候，待机本地唤醒，K2 为快门键，支持 SKU 30499 屏幕、触控检查、RGB 状态灯和可选 microSD |
| 最小 Agent | 具备原生 USB、16 MiB Flash 和 8 MiB Octal PSRAM 的 ESP32-S3，通过 USB 输入文本和验证本地记忆 |

所有板型都内置持久记忆和搜索。启用联网搜索需要配置服务。设备按实际启用且就绪的驱动提供身体工具。将 `agent.language` 设为 `zh-CN` 可用中文对话，DualEye 仍使用英文唤醒词。

## 安装与使用

先核对板型、外设和 PCB 修订版，再按[快速开始](docs/getting-started.zh-CN.md)备份、校验并安装对应固件。首次验收可先用 USB 写入、重启读回和删除一条临时记忆。需要语音或联网搜索时，再按[配置参考](docs/configuration.zh-CN.md)启用网络和服务。

已发布的 2.0.0 对应早期 DualEye 基线。主干源码与台架包各有对应构建。圆板已有无屏离线实机结果，显示、触控和真实服务联调的覆盖范围见[验证与发布](docs/release.zh-CN.md#实机与构建记录)。摄像头拍照与识图列入路线图。

## 架构与扩展

ESP32 平台提供 USB、网络和存储集成。Agent 负责任务与回执，板型配置选择外设的引脚和默认插件。插件 API 供设备侧注册工具。完整分层和两条交互路径见[架构](docs/architecture.zh-CN.md)。

[架构](docs/architecture.zh-CN.md) · [工具契约](docs/family-tools.zh-CN.md) · [插件 SDK](docs/plugin-sdk.zh-CN.md) · [开发与测试](docs/development.zh-CN.md) · [验证与发布](docs/release.zh-CN.md)

| 目录 | 内容 |
|---|---|
| `firmware/core` | 共享 C++ 会话、配置、工具和适配器 |
| `firmware/plugins` | 音频、音量、双眼、显示、Wi-Fi、唤醒、按键、触控、RGB 与 microSD |
| `firmware/boards` | 板型、共享引脚和板载 I²C 集成 |
| `firmware/platform/esp32` | ESP-IDF 启动、传输和存储集成 |
| `sdk/plugin` | 公共 C++ 插件接口与注册 API |
| `firmware/simulator` | 原生测试驱动和离线双眼预览 |
| `tools` | 构建、USB 设置、验证和打包 |
| `models/hi-pikoo` | TFLite 权重、checkpoint、策略和模型文档 |
| `training` | 训练与评估工具 |
| `hardware/enclosure` | DualEye 外壳 STL 和双语离线装配指南 |

## 下载、隐私与许可

已发布的 DualEye Release 提供固件和模型 ZIP、应用 BIN、清单及 SHA256SUMS。两个台架 ZIP 是 GitHub Actions 对应构建的产物。DualEye 唤醒权重随 Git 仓库提供，详见[模型说明](models/hi-pikoo/README.zh-CN.md)。

DualEye 和 Audio Board 的待机音频只用于本地唤醒。活动会话的语音和网络任务数据交给配置的服务商。应妥善保管私有 NVS 和导出文件。见[安全与隐私](SECURITY.zh-CN.md)。

原创源码、文档和 Pikoo 原创图形采用 **Apache-2.0**；唤醒权重及包含权重的固件另受**非商业模型条款**和第三方限制约束。再分发时保留声明和署名。

[LICENSE](LICENSE) · [NOTICE](NOTICE) · [模型条款](models/hi-pikoo/LICENSE.md) · [第三方来源](THIRD_PARTY.zh-CN.md) · [贡献指南](CONTRIBUTING.zh-CN.md)
