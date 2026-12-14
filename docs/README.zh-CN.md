# Pikoo 文档

[English](README.md) | **简体中文**

Pikoo 是运行在 ESP32-S3 上、为儿童设计的实时硬件 AI Agent。家长或开发者可以选择板型、启用插件并配置服务，再和孩子一起试一个看得见结果的小实验。

| 我想做什么 | 从哪里开始 | 第一个结果 |
|---|---|---|
| 了解 Pikoo | [Pikoo 能做什么](../README.zh-CN.md#pikoo-能做什么) → [亲子体验](agent.zh-CN.md) | 选定一个活动，知道需要哪些硬件。 |
| 没有板子，先试代码 | [运行样例](../examples/README.zh-CN.md) | 看到音量回执和模拟取景结果。 |
| 搭建第一台设备 | [选板](hardware-profiles.zh-CN.md) → [核对接线](hardware.zh-CN.md) → [首装](getting-started.zh-CN.md) | 通过 USB 读回一条已保存的记忆。 |
| 给设备加一项能力 | [插件清单](../firmware/plugins/README.zh-CN.md) → [SDK 教程](plugin-sdk.zh-CN.md) | 看懂一份 Skill 和它的插件声明、工具调用与回执。 |

## 和孩子一起用

- [日常使用](usage.zh-CN.md)介绍共享记忆、清单、联网提问和硬件控制。接入服务前先看[数据会去哪里](../SECURITY.zh-CN.md)。
- [圆板](audio-board.zh-CN.md)支持语音和[本机照片复核](camera.zh-CN.md)，[双眼板](dualeye.zh-CN.md)可以做表情，[ESP32-S3 Core 最小板](local-agent.zh-CN.md)适合做 USB 实验。
- [会话生命周期](conversation-lifecycle.zh-CN.md)介绍麦克风何时工作，以及打断、结束和静音的区别。[常见问题](faq.zh-CN.md)

## 理解硬件 Agent

- [Agent Core](../firmware/core/README.zh-CN.md) → [整体架构](architecture.zh-CN.md) → [跟踪一次任务](agent-execution.zh-CN.md)
- [硬件插件与 Skill](../firmware/plugins/README.zh-CN.md) → [能力与授权](capabilities.zh-CN.md) → [全部 20 个工具](family-tools.zh-CN.md)
- [任务记忆和本机文件](storage.zh-CN.md) · [共享记忆与上下文](context-memory.zh-CN.md) · [Hi Pikoo 唤醒模型](../models/hi-pikoo/README.zh-CN.md) · [评估与限制](../models/hi-pikoo/MODEL_CARD.zh-CN.md)

## 搭建与实验

- [开发与测试](development.zh-CN.md) · [接入新板](hardware-profiles.zh-CN.md) · [插件 SDK](../sdk/plugin/README.md) · [训练与评估唤醒模型](../training/README.zh-CN.md)
- [选装双眼板外壳](../hardware/enclosure/README.zh-CN.md) · [连接提示音](../firmware/plugins/interaction/prompts/README.md)

## 维护与开源

- [配置字段](configuration.zh-CN.md) · [固件、USB 与恢复](firmware.zh-CN.md) · [故障排查](troubleshooting.zh-CN.md)
- [构建与分发](release.zh-CN.md) · [公开检查](public-audit.zh-CN.md) · [参与贡献](../CONTRIBUTING.zh-CN.md) · [源码许可](../LICENSE) · [模型条款](../models/hi-pikoo/LICENSE.md) · [第三方声明](../THIRD_PARTY.zh-CN.md)

除另有说明，命令在源码根目录执行。把 `PORT` 换成设备的 USB 端口，私有文件放在 Git 之外。文档语言切换不改变设备语言。
