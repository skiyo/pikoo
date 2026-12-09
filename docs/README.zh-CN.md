# Pikoo 文档

[English](README.md) | **简体中文**

- **拿到板卡** [选型与首装](getting-started.zh-CN.md) → [离线记忆](usage.zh-CN.md#尝试本地工具) → [联网配置](configuration.zh-CN.md)
- **操作与维护** [交互和 USB 命令](usage.zh-CN.md) → [固件与备份](firmware.zh-CN.md) → [按状态排查](troubleshooting.zh-CN.md)
- **已有芯片，换块板** [架构分层](architecture.zh-CN.md) → [核对接线](hardware.zh-CN.md) → [添加板型 JSON](development.zh-CN.md#添加或修改板型)
- **新增芯片或模型工具** [插件 SDK](plugin-sdk.zh-CN.md) → [工具契约](family-tools.zh-CN.md) → [无板模拟](development.zh-CN.md#无板模拟硬件配置与快门)
- **查验收或下载固件** [验证记录与 CI 台架产物](release.zh-CN.md#实机与构建记录)

## 文档导航

| 指南 | 内容 |
|---|---|
| [快速开始](getting-started.zh-CN.md) | 下载、备份、安装和首次离线验证 |
| [使用指南](usage.zh-CN.md) | 各板型操作、语音和 USB 示例 |
| [配置参考](configuration.zh-CN.md) | 全部字段、限制、服务角色与协议要求 |
| [常见问题](faq.zh-CN.md) | 硬件、服务、隐私、模型和可靠性 |
| [故障排查](troubleshooting.zh-CN.md) | 现象、诊断和恢复路径 |
| [板型与外设](hardware-profiles.zh-CN.md) | 板型选择、扩展开关与台架检查 |
| [硬件](hardware.zh-CN.md) | 目标板、引脚、装配与电气检查 |
| [固件与 USB](firmware.zh-CN.md) | 构建、升级、配置、导入导出与恢复 |
| [功能边界](agent.zh-CN.md) | 支持的任务与验收示例 |
| [架构](architecture.zh-CN.md) | 职责、适配器、调度、取消与存储 |
| [插件 SDK](plugin-sdk.zh-CN.md) | 插件注册、工具、Skill 和执行回执 |
| [工具](family-tools.zh-CN.md) | 清单、记忆、身体控制、搜索与执行回执 |
| [上下文与记忆](context-memory.zh-CN.md) | 容量、生命周期、回执与备份边界 |
| [会话生命周期](conversation-lifecycle.zh-CN.md) | 状态、插话、告别、静音与重连 |
| [双眼](dualeye.zh-CN.md) | 表情优先级、左右映射、背光与离线预览 |
| [开发](development.zh-CN.md) | 环境、目录、测试与扩展 |
| [验证与发布](release.zh-CN.md) | 证据范围、打包、校验与发布流程 |
| [公开仓库质量](public-audit.zh-CN.md) | 公开检查、隐私与许可边界 |

## 专题资料

[外壳与打印](../hardware/enclosure/README.zh-CN.md) · [唤醒模型](../models/hi-pikoo/README.zh-CN.md) · [训练](../training/README.zh-CN.md) · [安全](../SECURITY.zh-CN.md) · [贡献](../CONTRIBUTING.zh-CN.md)

产品默认语言为英文。文档入口提供中英文切换，原始验证记录按各自版本阅读。命令里的 `PORT`、`/absolute/private/device.json` 是需要本地替换的占位值。除非特别说明，都在仓库或软件包根目录执行命令。文档列出的功能代表已实现支持，不代表兼容所有供应商或开发板。
