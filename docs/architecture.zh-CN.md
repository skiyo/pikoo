# ESP32-S3 硬件 Agent 的架构

[English](architecture.md) | **简体中文** · [文档目录](README.zh-CN.md)

三种实验板型使用同一套 [Agent Core](../firmware/core/README.zh-CN.md)。孩子可以请双眼板眨眼，也可以和圆板一起读卡片。这些差异来自板型配置、[硬件插件和对应的 Skill](../firmware/plugins/README.zh-CN.md)。Live 和推理模型运行在配置的服务端，设备负责判断授权并执行动作。[项目总览](../README.zh-CN.md) · [跟踪任务](agent-execution.zh-CN.md)

## 一次请求，三种保留时间

“把我们试飞纸飞机的过程写下来。”同一次请求可以产生一段口头回复、一条记录最后一次调整的简短进度和一份完整报告。三者的完成条件各自独立。没有存储卡也可以继续实验。

| 判断 | 负责模块 | 依据 |
|---|---|---|
| 模型可以看到什么 | [会话与策略](capabilities.zh-CN.md) | 本轮请求、相关上下文、可用工具和相应 Skill。私有设定来自 [USB 配置](configuration.zh-CN.md)。 |
| 哪些内容确实播过 | [播放与记忆](context-memory.zh-CN.md) | 对应代次完成播放的内容。打断或对齐不可靠时可能少记。 |
| 哪些内容可以再次打开 | [文件服务](files.zh-CN.md) | 完整创作正文、本地授权和成功的写卡回执。 |

## 从接线到可调用能力

```mermaid
flowchart TD
    B["板型 JSON · 引脚、总线与角色"] --> G["板型解析器"]
    G --> D["芯片驱动 · ES8311、OV5640、JD9853"]
    G --> I["交互预设 · BOOT 或 K1/K2/K3"]
    D <--> P["ESP32 平台 · 任务与总线"]
    D --> X["插件 · 音量、相机、屏幕"]
    M["plugin.json 与 SKILL.md"] --> K["编译期目录"]
    G --> K
    K --> X
    X --> C["SDK · 探测与 Skill"]
    X --> T["工具执行器"]
    C --> A["Agent · 能力与工具注册表"]
    I <--> A
    A --> T
    T --> X
```

## 模块与职责

以眨眼为例。[双眼板配置](../firmware/boards/waveshare-dualeye-1.28.json)选择双眼显示模式。屏幕就绪后，[双眼 Skill](../firmware/plugins/eyes/SKILL.md) 描述动作，[`body_perform`](../firmware/plugins/body/plugin.hpp) 提供对应选项。使用单屏的圆板也能用同一个工具管理会话，但动作列表中没有眨眼。

| 层 | 位置 | 职责 |
|---|---|---|
| ESP32-S3 平台 | `firmware/platform/esp32/` | 启动、任务、USB、传输、板载存储和共享总线 |
| Agent 内核 | `firmware/core/` | 会话、上下文、持久记忆、工具调度与 Live、LLM、Search 接口 |
| 硬件插件和驱动 | `firmware/plugins/` | 能力接口与具体芯片实现，例如 `audio` 使用 ES7210／ES8311，`display` 使用 JD9853 或 GC9A01 |
| 硬件配置 | `firmware/boards/` | 只存 JSON，描述总线、地址、引脚、实例、逻辑角色及默认启动值 |
| 交互预设 | `firmware/plugins/interaction/` | 挂件的回铃、问候、开麦与退场时序，以及用户输入的处理策略 |
| 公共插件 SDK | `sdk/plugin/` | C++ 插件就绪状态、工具注册、Skill 和执行回执 |

圆板一次读取 TCA9555 端口获得 K1（`conversation`，EXIO9）、K2（`camera`，EXIO10）和 K3（`shutter`，EXIO11）。`camera_companion` 的会话任务负责状态切换。双眼板保留 BOOT 与 `companion` 预设。

硬件基线为 ESP32-S3、16 MiB Flash、8 MiB Octal PSRAM 和原生 USB Serial/JTAG。增加同平台、已支持驱动的接线组合时新增 JSON；增加芯片支持时先补驱动。 [板型与外设](hardware-profiles.zh-CN.md) · [插件 SDK](plugin-sdk.zh-CN.md)

## 运行时职责

| 层次 | 输入与职责 | 实现 |
|---|---|---|
| 会话 | 从 Live 事件和 USB 输入组织上下文，处理插话和最终回传 | [Agent](../firmware/core/pikoo_agent.cpp) |
| 能力 | 通过编入的插件和状态探测生成连接摘要、权限标签及可用 Skill | [插件与 Skill](../firmware/plugins/README.zh-CN.md) · [注册](../firmware/core/include/pikoo_runtime.hpp) |
| 策略与工具 | 根据最新发言筛选工具，复查参数与可用性，再顺序执行 | [策略](../firmware/core/include/pikoo_policy.hpp) · [后端](../firmware/core/pikoo_backend.cpp) |
| 记忆 | 会话核对修改与回执，存储任务串行提交 SQLite 事务 | [策略](../firmware/core/memory/storage.inc) · [数据库](../firmware/core/pikoo_store.cpp) · [挂载与队列](../firmware/platform/esp32/main/flash_memory.cpp) |
| 文件 | 仅接受已授权成品或复核过的照片，文件服务管理编号、验签与删除 | [文件服务](../firmware/core/pikoo_files.cpp) · [作品库](../firmware/platform/esp32/main/library.inc) |

## 调度与取消

实时音频独立于后端 HTTP。一次委派同一时刻只执行一个后端 HTTP 请求。标准化搜索结果上限 16 KiB，HTTP 响应上限 64 KiB。[执行时限](agent-execution.zh-CN.md)区分常规任务、天气预报、硬件动作和确认后的图片传输。

会话任务维护当前对话。SQLite 任务在独立视图上执行已授权的操作，完成后向会话任务返回回执。取消会使未完成的令牌失效并切换播放代次，防止旧音频重播。已提交的操作不会因插话撤销。[异步工具](plugin-sdk.zh-CN.md) · [语音生命周期](conversation-lifecycle.zh-CN.md)

### 资源不足时谁先让路

圆板长按 K1 挂断时，按键任务先关闭本地采音通路并停止播放。Live 发送任务负责释放连接，最后一个网络使用者退出后再关无线电。[播放缓冲](../firmware/core/include/pikoo_playback.hpp)按需分配固定大小的 PCM 页，保留 900 毫秒启动缓冲与 10 毫秒输出分块。播放进度用计数器传递。解码器检查整条消息长度，每次处理最多 4 KiB Base64。

[资源管理器](../firmware/core/include/pikoo_resources.hpp)为 Live 建连、视觉、普通推理和摘要提供最多两个并发名额。Live 建连完成后释放名额。首次申请要求内部可用 24 KiB、最大连续块 6 KiB、DMA 可用 8 KiB、DMA 最大连续块 4 KiB、PSRAM 可用 384 KiB。并发时分别提高到 48、12、16、4、768 KiB。DMA 和内部内存有重叠，不能相加。这些是首轮准入阈值，仍待实机校准。

播放期间，新的 HTTP 请求要求至少有 250 毫秒音频缓冲。麦克风队列占用须低于四分之一，最近一轮会话处理须在 20 毫秒预算内。[网络调度](../firmware/platform/esp32/main/network_budget.hpp)会在内存紧张时释放空闲连接，自动摘要先让路。已确认照片可以排队，超过期限则退回复核，重新确认后才能再发。视觉任务可以在同一使用范围内复用自己的健康连接。

显示健康检查区分主动休眠、等待资源和传输。只有显示任务确认 DMA 完成后才能复用对应缓冲区。故障时尝试一次受控恢复，仍被隔离时可以按 K2 重新探测。照片需要重新完整渲染才能确认。工作时按键读取错误的退避上限为 40 毫秒，采样中断后需要全部松键。

## 网络与内存

服务连接验证 TLS 证书，默认直连。可选 HTTPS CONNECT 对外层连接单独鉴权，服务 TLS 仍端到端。API 不跟随重定向。

同一文字委派内，工作任务可复用已完整读取响应、同源且代理配置相同的 HTTP 连接。取消、响应不完整、收到 `Connection: close`、新任务或空闲 15 秒都会释放连接。未收到完整推理响应就发生传输故障时，可在原期限内重试一次。HTTP 错误、取消或到期即停止。收到完整响应后才执行工具。**照片上传不会自动重试。**

ESP32-S3 上 cJSON 优先分配 PSRAM，为 Wi-Fi、TLS 和 DMA 留出内部内存。音频为单声道 PCM16，支持 16/24 kHz，使用 900 ms 预缓冲与有界 PSRAM 队列。USB 状态提供内部堆低水位、最大连续块、后端栈余量和队列峰值；这些板上指标与桌面 RSS 不同。

## 圆板的视觉并发

[对照两种通话时序](parallel-vision.zh-CN.md) · [各服务能接触哪些数据](../SECURITY.zh-CN.md) · [测量相机和语音并发](stability.zh-CN.md)

[照片控制器](../firmware/platform/esp32/main/photo_controller.inc)负责取景、复核和结果，实体确认识图时才申请联网。语音控制器独立申请联网。任一方结束后，另一方仍可继续使用网络。

- [视觉任务](../firmware/platform/esp32/main/vision_worker.inc)一次只处理一张已复核、只读的照片。取消旧请求后，若传输尚未退出，最多暂存一个新请求。独立 HTTPS 客户端以 1 KiB 为单位流式发送 Base64，完成后关闭连接，绝不自动重发 JPEG。
- [普通推理任务](../firmware/platform/esp32/main/backend_worker.inc)可以并行推进。识图时暂停后台记忆整理，资源紧张时释放空闲连接并暂缓新请求。暂定并发条件为内部空闲至少 48 KiB、连续块至少 12 KiB、PSRAM 空闲至少 768 KiB，上传队列低于四分之一。视觉单独请求的三个内存门槛为 24、6 和 384 KiB，队列低于一半。需要用实机校准，使用代理时还要覆盖两层 TLS。
- 会话任务校验相机流程、照片、请求三个编号，匹配后保留画面并处理观察结果。等待对话空隙或独立预连接就绪，再提交一次引用形式的观察结果。`session.commentary.appended` 匹配只说明服务已接收。首个有效语音写入 I²S、播放排空另行记录。Live 使用连续音频流，已有对话中回执后的第一段有效声音只能估算时延，无法证明具体说了什么。

圆板把取景帧、复核图、JPEG、缩略图以及相机、显示、视觉和推理任务栈放在 PSRAM。Live 的 12 KiB WebSocket 栈仍需一块连续的片内内存。为给它和 DMA 留空间，[圆板构建配置](../firmware/sdkconfig.audio.defaults)允许部分网络静态数据使用 PSRAM，并关闭两项用片内空间换取 Wi-Fi 峰值吞吐量的优化。升级旧构建环境时，用新的 `PIKOO_BUILD_DIR` 生成配置，避免复用旧的 `sdkconfig`。

在 `session trace` 中，`ws_stack_room` 是创建任务前片内最大连续块的字节数。`ws_event_error` 和 `ws_start_error` 分别记录事件注册和启动错误。视觉请求首次推迟时，`vision_ram` 和 `vision_block` 分别记录片内空闲总字节数和最大连续块。

[按键与确认](camera.zh-CN.md) · [实机验收](stability.zh-CN.md)

## 存储边界

私有配置位于 `agent_secret`，`agent_data` 只用于迁移。板载 SQLite 保存共享记忆，RAM 保留近期对话。独立的 SD 插件处理照片和成品。参见[任务记忆和本机文件](storage.zh-CN.md)。

[生命周期](conversation-lifecycle.zh-CN.md) · [工具](family-tools.zh-CN.md) · [开发](development.zh-CN.md)
