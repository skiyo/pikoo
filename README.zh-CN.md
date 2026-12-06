# 🐱 Hi Pikoo · 硬件 AI Agent

[English](README.md) | **简体中文**

Pikoo 是运行在 ESP32-S3 上的硬件 Agent。设备负责会话、本地清单和记忆、搜索与工具执行。Agent 内置 Live、LLM、Search 的 OpenAI 协议接口。各板型按需装配 Wi-Fi、按键、音频、音量、显示和存储卡插件。

[快速开始](docs/getting-started.zh-CN.md) · [板型与外设](docs/hardware-profiles.zh-CN.md) · [使用指南](docs/usage.zh-CN.md) · [全部文档](docs/README.zh-CN.md)

![Pikoo 双眼板外壳概念](docs/images/pikoo-enclosure.webp)

## 选择板型

| 板型 | 交互方式 |
|---|---|
| DualEye 1.28 | 本地 “Hi, Pikoo” 唤醒、BOOT 键、双眼表情 |
| Audio Board v1.1 | 长按 K2 开启或结束对话，待机停止收音，支持 SKU 30499 屏幕、触控检查、RGB 状态灯和可选 microSD |
| 最小 Agent | 具备原生 USB、16 MiB Flash 和 8 MiB Octal PSRAM 的 ESP32-S3，通过 USB 输入文本和验证本地记忆 |

所有板型都内置持久记忆和搜索。启用联网搜索需要配置服务。设备按实际启用且就绪的驱动提供身体工具。将 `agent.language` 设为 `zh-CN` 可用中文对话，DualEye 仍使用英文唤醒词。

## 安装与使用

1. 选择板型并核对实物，使用 ESP-IDF 5.5.5 构建此版本，或取得相同源码版本的构建产物。[已发布的 2.0.0 Release](https://github.com/skiyo/pikoo/releases/tag/v2.0.0) 提供较早的 DualEye 包。Audio Board 和最小 Agent 的台架 ZIP 由 GitHub Actions 生成。
2. 通过 USB 创建并验证这块板的完整 Flash 备份。按[快速开始](docs/getting-started.zh-CN.md)完成板型核对、试运行和安装。
3. 配置 2.4 GHz Wi-Fi 和推理。需要语音时配置 Live，需要联网搜索时配置检索服务。协议要求见[配置参考](docs/configuration.zh-CN.md)。
4. 写入并读回一条临时记忆。DualEye 说 “Hi, Pikoo”，新圆板长按 K2，最小 Agent 用 USB 控制台。

新圆板的显示、触控和语音仍待实机验收。摄像头拍摄与识图为后续工作。

## 架构与扩展

```mermaid
flowchart LR
    IO[USB / 按键 / 唤醒 / 音频 / 显示] <--> Agent[ESP32 C++ Agent]
    Agent <--> Store[(本地清单 / 记忆 / 上下文)]
    Agent <--> Reason[配置的推理服务]
    Agent <--> Search[配置的搜索服务]
    Agent <--> Voice[配置的 Live 服务]
```

Agent 校验工具并提交本地变更，为后台网络任务设置期限和取消机制。板级驱动声明固件可用的能力。选择服务时，请核对服务端实际实现的协议和事件。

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

DualEye 待机音频只用于本地唤醒，新圆板待机停采。活动会话的语音和网络任务数据交给配置的服务商。应妥善保管私有 NVS 和导出文件。见[安全与隐私](SECURITY.zh-CN.md)。

原创源码、文档和 Pikoo 原创图形采用 **Apache-2.0**；唤醒权重及包含权重的固件另受**非商业模型条款**和第三方限制约束。再分发时保留声明和署名。

[LICENSE](LICENSE) · [NOTICE](NOTICE) · [模型条款](models/hi-pikoo/LICENSE.md) · [第三方来源](THIRD_PARTY.zh-CN.md) · [贡献指南](CONTRIBUTING.zh-CN.md)
