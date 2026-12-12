# Agent 架构

[English](architecture.md) | **简体中文**

Pikoo 的 Agent 是共享的 C++ 软件内核。每块板用同一套 ESP32-S3 平台，板型 JSON 在构建时选择驱动、接线、逻辑角色和交互预设。最小固件通过 USB 使用板载记忆。

```mermaid
flowchart TB
    Profile["板型 JSON · 接线与默认扩展"]
    Preset["交互预设 · 快门与会话时序"]
    Drivers["芯片驱动 · TCA9555 或 GPIO"]
    Plugins["能力插件 · 按键 音频 音量"]
    Platform["ESP32-S3 平台 · 任务 USB 总线 板载存储"]
    Agent["共享 Agent · 会话 记忆 工具调度"]
    Services["外部服务 · Live LLM Search"]
    SDK["公共插件 SDK · 工具与 Skill"]
    Profile --> Drivers
    Profile --> Preset
    Drivers <--> Platform
    Drivers <--> Plugins
    Plugins --> Preset
    Preset <--> Agent
    Plugins <--> Agent
    Platform <--> Agent
    Agent <--> Services
    SDK -.-> Plugins
    SDK -.-> Agent
```

## 模块与职责

| 层 | 位置 | 职责 |
|---|---|---|
| ESP32-S3 平台 | `firmware/platform/esp32/` | 启动、任务、USB、传输、板载存储和共享总线 |
| Agent 内核 | `firmware/core/` | 会话、上下文、持久记忆、工具调度与 Live、LLM、Search 接口 |
| 硬件插件和驱动 | `firmware/plugins/` | 能力接口与具体芯片实现，例如 `audio` 使用 ES7210／ES8311，`display` 使用 JD9853 或 GC9A01 |
| 硬件配置 | `firmware/boards/` | 只存 JSON，描述总线、地址、引脚、实例、逻辑角色及默认启动值 |
| 交互预设 | `firmware/plugins/interaction/` | 挂件的回铃、问候、开麦与退场时序，以及用户输入的处理策略 |
| 公共插件 SDK | `sdk/plugin/` | C++ 插件就绪状态、工具注册、Skill 和执行回执 |

圆板上的 K1、K2 分别接 TCA9555 的 P11、P12，对应 `camera` 和 `conversation`。两个角色都可以接直连 GPIO，继续使用 `camera_companion`。`companion` 保留 DualEye 的 BOOT 和双眼交互。屏幕驱动、原生面板几何和 `display_view` 在配置里分别指定，当前支持对应的双圆屏和单屏布局。

首版目标为 ESP32-S3、16 MiB Flash、8 MiB Octal PSRAM 和原生 USB Serial/JTAG。增加同平台、已支持驱动的接线组合时新增 JSON；增加芯片支持时先补驱动。 [板型与外设](hardware-profiles.zh-CN.md) · [插件 SDK](plugin-sdk.zh-CN.md)

## 一次委派的过程

### USB 离线记忆

1. 设备进入静音待机后，从 USB 发送 `agent memory`，添加一条明确指定的临时记忆。
2. Agent 校验操作并提交到板载 Flash 的 `agent_data`。最小 Agent 也可执行此路径。
3. 重启后通过 USB 列出记忆，读回条目，再删除测试项。完整命令见[使用指南](usage.zh-CN.md#尝试本地工具)。

### 语音调节音量

1. 按键或本地唤醒启动会话。Live 就绪后，Agent 根据转写和客户端委派创建后端任务。
2. LLM 收到可用工具的参数定义和音量插件的 Skill。用户说「声音大一点」时，模型可调用 `body_set_audio`，传入 `{"mode":"delta_db","value":3}`。
3. Agent 在派发前检查音量插件是否就绪，设备执行器校验参数及调用 ID，并将增益调整交给驱动。
4. 驱动返回实际增益、是否生效和是否保存。Agent 将已执行的步骤反馈给 Live，再按同一委派 ID 回传最终结果。执行失败和保存失败有各自的回执。

已提交的数据在后续语音失败后仍然保留。调用 ID 回执在保留窗口内防止重复执行。身体候选路由会合并同一段转写并保留否定和引用尾句。身体委派等待 2.5 秒静默窗口，由前台推理判断完整意图。

## 调度与取消

实时音频任务不等待后端 HTTP。最多同时执行一个后端 HTTP 请求，每项任务最多四轮模型调用、总期限 30 秒，搜索期限 8 秒。HTTP 响应上限 64 KiB，标准化搜索结果上限 16 KiB。

只有会话任务可以修改家庭状态。工作任务结果携带请求标识，取消时先使标识失效，再处理迟到数据。播放代次避免插话后重播旧样本。告别立即取消后端工作，同时允许告别音频排空。

## 网络与内存

远程服务连接验证 TLS 证书，默认直连。可选 HTTPS CONNECT 建立独立鉴权的外层连接，服务 TLS 仍端到端。API 不跟随重定向。同一委派内，完整消费后的连接仅在同源且代理配置一致时复用；取消、不完整响应、`Connection: close`、新任务或空闲 15 秒会丢弃连接。未收到完整推理响应的传输失败允许在原期限内按同一请求重试一次；取消、HTTP 错误和到期不重试，收到完整响应后才执行工具。

ESP32-S3 上 cJSON 优先分配 PSRAM，为 Wi-Fi、TLS 和 DMA 留出内部内存。音频为单声道 PCM16，支持 16/24 kHz，使用 900 ms 预缓冲与有界 PSRAM 队列。USB 状态提供内部堆低水位、最大连续块、后端栈余量和队列峰值；这些板上指标与桌面 RSS 不同。

## 存储边界

`agent_secret` 使用可替换的普通 NVS 保存服务设置；`agent_data` 使用双槽快照保存清单、记忆、有界上下文与回执。音量、亮度和安装方向是独立设备设置，临时表情与视线不写入 Flash。容量见[上下文与记忆](context-memory.zh-CN.md)，物理访问和服务商边界见[安全说明](../SECURITY.zh-CN.md)。

[生命周期](conversation-lifecycle.zh-CN.md) · [工具](family-tools.zh-CN.md) · [开发](development.zh-CN.md)
