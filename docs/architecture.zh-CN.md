# Agent 架构

[English](architecture.md) | **简体中文**

Pikoo 在 ESP32-S3 上运行一个共享的 C++ Agent。每个固件用一份 JSON 组装 ESP32-S3 的接线、外设驱动和默认插件。硬件插件通过稳定的能力接口交给同一个 Agent。最小固件通过 USB 验证本地记忆，语音和联网任务可以按需求接上相应插件和服务。

```mermaid
flowchart TB
    Board["板型适配 · 引脚、外设与默认值"] --> Plugins["硬件插件 · 音频、双眼、Wi-Fi 等"]
    Plugins <--> Platform["ESP32 平台 · ESP-IDF 与设备 I/O"]
    USB["USB 控制台"] <--> Platform
    Platform <--> Agent["共享 Agent · 会话、记忆与工具"]
    Platform <--> Flash["板载 Flash · NVS"]
    Agent <-->|"经平台传输与 Wi-Fi"| Services["外部服务 · Live、LLM、Search"]
    SDK["公共 C++ 插件 SDK"] -.-> Plugins
    SDK -.-> Agent
```

## 模块与职责

| 层 | 位置 | 职责 |
|---|---|---|
| ESP32-S3 平台 | `firmware/platform/esp32/` | ESP-IDF 启动、任务、USB、网络传输、板载存储与共享 I²C 总线 |
| Agent 内核 | `firmware/core/` | 会话、短期上下文、持久记忆、工具调度，以及 Live、LLM、Search 协议接口 |
| 硬件插件 | `firmware/plugins/` | 按能力组织，由 ES7210／ES8311、JD9853、GC9A01、TCA9555、AXS5106L、WS2812 和 SDMMC 等实现 |
| 硬件配置 | `firmware/boards/` | JSON 描述芯片、实例、引脚、逻辑角色和默认开关 |
| 公共插件 SDK | `sdk/plugin/` | C++ 插件描述、工具注册接口和调用契约，注册由内核实现 |

同一组接线和外设可共用一个板型配置。换引脚或调整默认选配时修改板型。换屏幕控制器或音频芯片时给对应插件增加驱动，再在板型中组装。Audio Board v1.1 的 K2 经 I²C 扩展器读取，DualEye 使用 BOOT、本地唤醒和双圆屏。两者调用同一个 Agent。板型细节和开发入口见[板型与外设](hardware-profiles.zh-CN.md)和[插件 SDK](plugin-sdk.zh-CN.md)。

挂件的 `camera_companion` 管理回铃、问候、开麦和退场；`companion` 保留双眼交互。K2 经 TCA9555 接入只是配线方式，同一快门角色也能绑定 GPIO。模拟器使用同一份配置解析器和挂件状态机。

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
