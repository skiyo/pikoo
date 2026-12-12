# Pikoo · 硬件 AI Agent 3.0

[English](README.md) | **简体中文**

Pikoo 是运行在 ESP32-S3 上的硬件 AI Agent。它能查到这块板上有哪些可用的硬件，把家庭记忆保存在本地，并核对每个动作的执行结果。语音、推理和搜索可以分别接入兼容的服务。

**[第一次安装](docs/getting-started.zh-CN.md)** · [使用 Pikoo](docs/usage.zh-CN.md) · [构建与验证](docs/release.zh-CN.md) · [全部文档](docs/README.zh-CN.md)

![Pikoo 双眼板外壳概念图](docs/images/pikoo-enclosure.webp)

## Pikoo 能做什么

| 试着说 | 如何判断结果 |
|---|---|
| “记住我的默认城市是上海。”再问“明天会下雨吗？” | 从[明确保存的记忆](docs/context-memory.zh-CN.md)取城市，结合本地日期和有来源的天气预报回答。需要校时并配置搜索。 |
| “帮我读一下这页书。” | 在圆板背屏[复核照片](docs/camera.zh-CN.md)，按 K1 或点对钩才发送。 |
| “查一下 ESP-IDF 的官方仓库，给我来源。” | 核对[搜索服务](docs/configuration.zh-CN.md)返回的链接。 |
| “把声音调大一点，再关掉屏幕。” | 分别核对实际增益和屏幕状态。第二步失败时，已完成的第一步仍生效。 |
| “不要打开摄像头。” | 否定句不会授权打开相机。 |

## Agent 如何工作

```mermaid
flowchart TD
    U["语音"] --> L["Live · 语音与委派"]
    L <--> A["Agent · 会话与任务"]
    D["USB 与按键"] --> A
    A <--> C["能力注册表与 Skill"]
    A <--> M["板载记忆"]
    A --> R["LLM · 提出工具调用"]
    R --> P["TurnPolicy · 校验本轮授权"]
    P --> T["工具注册表 · 复查与派发"]
    T --> H["硬件插件"]
    T --> S["时间、天气与检索"]
    T --> M
    H --> E["执行回执与错误"]
    S --> E
    M --> E
    E --> A
```

Live 连接时收到设备能力摘要，推理服务每轮获得当前工具和 Skill。设备执行前再次核对用户最新指令与硬件状态。直接通过 USB 读写记忆可全程离线。[跟踪一次请求](docs/agent-execution.zh-CN.md) · [授权机制](docs/capabilities.zh-CN.md)

## 选择硬件

| 板型 | 适用场景 | 首次检查 |
|---|---|---|
| [Audio Board v1.1 圆板](docs/audio-board.zh-CN.md) | 语音和视觉，配 SKU 30499 背屏、OV5640、触控和灯环 | K2 对话，长按 K1 本地取景 |
| [DualEye 1.28 双眼板](docs/dualeye.zh-CN.md) | 语音、双圆屏表情与视线 | BOOT 键或喊 “Hi, Pikoo” |
| [ESP32-S3 最小板](docs/hardware-profiles.zh-CN.md) | 无外设的 USB 开发和本地记忆 | USB 读回。联网需用 `--wifi` 构建。 |

## 快速开始

1. [选板并从源码构建](docs/getting-started.zh-CN.md)，使用 ESP-IDF 5.5.5，首装前备份板卡。两块语音板默认内置 [Hi Pikoo](models/hi-pikoo/README.zh-CN.md)。CI 只提供不含权重的 Core 固件包。
2. [写入一条临时记忆](docs/usage.zh-CN.md#尝试本地工具)，重启读回并按 ID 删除。全程无需服务密钥。
3. [配置服务](docs/configuration.zh-CN.md)。英文对话使用 `en`，中文使用 `zh-CN`，唤醒词仍为 “Hi, Pikoo”。

## 开发自己的 Pikoo

[用 JSON 适配板型](docs/hardware-profiles.zh-CN.md) · [接入驱动或服务](docs/development.zh-CN.md) · [开发插件](docs/plugin-sdk.zh-CN.md) · [运行音量与相机样例](examples/README.zh-CN.md) · [插件与 Skill 清单](firmware/plugins/README.md) · [工具参考](docs/family-tools.zh-CN.md) · [参与贡献](CONTRIBUTING.zh-CN.md)

Agent 3.0 当前提供面向新装设备的 `3.0.0-dev` [开发固件](VERSION)。插件 SDK 和设备配置使用 v1，家庭快照使用 v2。[构建与验证](docs/release.zh-CN.md)

## 隐私与许可

待机唤醒音频在本地处理。活动请求可能向所配置的服务发送语音、相关记忆或检索词。照片需要在设备上确认发送。[数据流与安全](SECURITY.zh-CN.md)

原创源码采用 [Apache-2.0](LICENSE)。[唤醒权重](models/hi-pikoo/LICENSE.md)仅供非商业使用。复用前请阅读[模型卡](models/hi-pikoo/MODEL_CARD.zh-CN.md)与[第三方条款](THIRD_PARTY.zh-CN.md)。
