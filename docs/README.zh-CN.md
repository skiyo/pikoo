# Pikoo 文档

[English](README.md) · **简体中文** · [Pikoo](../README.zh-CN.md)

[下载与安装](#downloads) · [查看通话中共享了什么](parallel-vision.zh-CN.md) · [隐私控制](../SECURITY.zh-CN.md)

**使用与体验** · [挑一个实验](agent.zh-CN.md) → [选板](hardware-profiles.zh-CN.md) → [检查接线](hardware.zh-CN.md) → [首次搭建](getting-started.zh-CN.md) → [试一次本地记忆](usage.zh-CN.md#尝试本地工具)。

**开发与扩展** · [运行离线示例](../examples/README.zh-CN.md) → [跟踪一次请求](agent-execution.zh-CN.md) → [理解系统架构](architecture.zh-CN.md) → [扩展硬件](plugin-sdk.zh-CN.md)。

> 已经装过 Pikoo？刷写前先[识别存储布局](storage.zh-CN.md)。备用设备完成断电和读回验证前，迁移只做预检。

## 和孩子一起用

| 我想做什么 | 阅读入口 | 核对结果 |
|---|---|---|
| 对话或插话 | [圆板](audio-board.zh-CN.md) · [双眼板](dualeye.zh-CN.md) · [会话生命周期](conversation-lifecycle.zh-CN.md) | 区分收听、播放、待机和静音。 |
| 接着上次做 | [日常操作](usage.zh-CN.md) · [上下文与记忆](context-memory.zh-CN.md) | 找到进度，试着更正或遗忘。 |
| 边看边聊 | [视频通话](camera.zh-CN.md) · [媒体协作](parallel-vision.zh-CN.md) | 分别核对麦克风与镜头。 |
| 浏览旧照片和作品 | [相册与作品库](files.zh-CN.md) · [存储](storage.zh-CN.md) | 分别核对文件和记忆。 |
| 管理隐私 | [数据去向](../SECURITY.zh-CN.md) · [配置](configuration.zh-CN.md) · [常见问题](faq.zh-CN.md) | 了解服务商、授权和删除范围。 |

## 理解硬件 Agent

- [Agent Core](../firmware/core/README.zh-CN.md) → [系统架构](architecture.zh-CN.md) → [执行和取消](agent-execution.zh-CN.md)
- [插件清单](../firmware/plugins/README.zh-CN.md) → [能力发现与授权](capabilities.zh-CN.md) → [工具与回执](family-tools.zh-CN.md)
- [记忆策略](context-memory.zh-CN.md) → [SQLite、Flash 与迁移](storage.zh-CN.md) · [Live、LLM 和 Search](configuration.zh-CN.md)

### 追踪一通视频

[配置 Live](configuration.zh-CN.md) → [跟踪音视频](parallel-vision.zh-CN.md) → [核对 USB 证据](usb.zh-CN.md)

## 搭建与实验

- [最小 USB 板](local-agent.zh-CN.md) · [接入新板](hardware-profiles.zh-CN.md) · [SDK v1](../sdk/plugin/README.md) · [插件教程](plugin-sdk.zh-CN.md)
- [唤醒模型](../models/hi-pikoo/README.zh-CN.md) · [模型卡](../models/hi-pikoo/MODEL_CARD.zh-CN.md) · [训练](../training/README.zh-CN.md) · [提示音](../firmware/plugins/interaction/prompts/README.md)
- 3D 打印 · [圆板 R6.1 外壳](../hardware/audio-board-enclosure/README.zh-CN.md) · [双眼板外壳](../hardware/enclosure/README.zh-CN.md)

## 维护与开源

- [USB 命令](usb.zh-CN.md) · [固件与恢复](firmware.zh-CN.md) · [故障排查](troubleshooting.zh-CN.md) · [会话追踪与实机验收](stability.zh-CN.md)
- [开发与测试](development.zh-CN.md) · [构建与分发](release.zh-CN.md) · [公开检查](public-audit.zh-CN.md) · [参与贡献](../CONTRIBUTING.zh-CN.md)
- [源码许可](../LICENSE) · [模型条款](../models/hi-pikoo/LICENSE.md) · [第三方声明](../THIRD_PARTY.zh-CN.md)

命令默认从仓库根目录执行。把 `PORT` 换成设备端口，私有文件放在 Git 之外。文档语言切换不会修改设备语言。

<a id="downloads"></a>

## 下载与版本

**[3.0 RC 2](https://github.com/skiyo/pikoo/releases/tag/v3.0.0-rc.2)** · [圆板免编译安装](quick-install.zh-CN.md) · [备份与恢复](firmware.zh-CN.md) · [本次变化](release.zh-CN.md#media-changes)
