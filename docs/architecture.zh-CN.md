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

圆板一次读取 TCA9555 上的 K1（`call`，EXIO9）、K2（`camera`，EXIO10）和 K3（`library`，EXIO11）。

硬件基线为 ESP32-S3、16 MiB Flash、8 MiB Octal PSRAM 和原生 USB Serial/JTAG。增加同平台、已支持驱动的接线组合时新增 JSON；增加芯片支持时先补驱动。 [板型与外设](hardware-profiles.zh-CN.md) · [插件 SDK](plugin-sdk.zh-CN.md)

## 运行时职责

| 层次 | 输入与职责 | 实现 |
|---|---|---|
| 会话 | 从 Live 事件和 USB 输入组织上下文，处理插话和最终回传 | [Agent](../firmware/core/pikoo_agent.cpp) |
| 能力 | 通过编入的插件和状态探测生成连接摘要、权限标签及可用 Skill | [插件与 Skill](../firmware/plugins/README.zh-CN.md) · [注册](../firmware/core/include/pikoo_runtime.hpp) |
| 策略与工具 | 根据最新发言筛选工具，复查参数与可用性，再顺序执行 | [策略](../firmware/core/include/pikoo_policy.hpp) · [后端](../firmware/core/pikoo_backend.cpp) |
| 记忆 | 会话核对修改与回执，存储任务串行提交 SQLite 事务 | [策略](../firmware/core/memory/storage.inc) · [数据库](../firmware/core/pikoo_store.cpp) · [挂载与队列](../firmware/platform/esp32/main/flash_memory.cpp) |
| 文件 | SD 任务核验签名照片和作品。短按 K2 可保存当前显示帧的 JPEG。自动视频采样不会写卡。 |

## 调度与取消

实时音频独立于后端 HTTP。一次委派同一时刻只执行一个后端 HTTP 请求。标准化搜索结果上限 16 KiB，HTTP 响应上限 64 KiB。[执行时限](agent-execution.zh-CN.md)区分常规任务、天气预报、硬件动作和确认后的图片传输。

会话任务维护当前对话。SQLite 任务在独立视图上执行已授权的操作，完成后向会话任务返回回执。取消会使未完成的令牌失效并切换播放代次，防止旧音频重播。已提交的操作不会因插话撤销。[异步工具](plugin-sdk.zh-CN.md) · [语音生命周期](conversation-lifecycle.zh-CN.md)

### 资源不足时谁先让路

圆板一次读取三键。K1 挂断时先停采音和播放，再清理连接。采样中断后必须全部松开。显示任务等待 DMA 完成或隔离缓冲区。屏幕故障会撤销共享，保留语音。

[资源管理器](../firmware/core/include/pikoo_resources.hpp)和[网络准入](../firmware/platform/esp32/main/network_budget.hpp)保护音频与 DMA 余量。Live 建连和高开销 HTTP 任务共用有限预算，自动摘要优先让路。视频编码与音频发送分别执行。内部可用 RAM 和 DMA 最大连续块需实机核对。

## 网络与内存

服务连接验证 TLS 证书，默认直连。可选 HTTPS CONNECT 对外层连接单独鉴权，服务 TLS 仍端到端。API 不跟随重定向。

委托任务在同一来源和代理策略下可以复用已读完响应的 HTTP 连接。不重复提交已经部分发送的操作。Live 画面与语音共用对等连接。

ESP32-S3 上 cJSON 优先分配 PSRAM，为 Wi-Fi、TLS 和 DMA 留出内部内存。音频为单声道 PCM16，支持 16/24 kHz，使用 900 ms 预缓冲与有界 PSRAM 队列。USB 状态提供内部堆低水位、最大连续块、后端栈余量和队列峰值；这些板上指标与桌面 RSS 不同。

## 圆板的并行视频

[取景](../firmware/platform/esp32/main/preview_controller.inc)在拨号时启动。[镜头控制](../firmware/platform/esp32/main/video_lens.inc)等本地显示、对话和收音都就绪后，才授权本轮画面。发送端一次只处理一幅抽样 H.264 画面。槽位忙或代次失效时放弃该帧，音频不等待编码。

K1 挂断同时关闭音视频。负载引起的暂停可在连续健康五秒后重试一次。[后台 HTTP](../firmware/platform/esp32/main/backend_worker.inc)仍可处理委托任务。[K2 快门](../firmware/plugins/camera/live_snapshot.hpp)在首次按下时暂留一张只读 JPEG，只有有效短按松手后才提交到独立的单生产者、单消费者队列。为取景保留三个 JPEG 槽，另有初始最多四个槽共享原图，无需复制整张照片。积压时相机任务每帧最多增配一个 64 KiB 槽，待保存上限为 12 张。扩容须保留 Live 内存门槛和额外 256 KiB 工作空间，积压消退后释放额外槽。每次保存各自绑定序号、卡片代次和经历引用。迟到的回执只能释放自己的名额。空闲时，[关联回执](../firmware/core/include/pikoo_photo_links.hpp)可将已保存的照片与确认过的经历对应起来。

[媒体时序](parallel-vision.zh-CN.md) · [操作](camera.zh-CN.md) · [验收](stability.zh-CN.md)

## 存储边界

私有配置位于 `agent_secret`，`agent_data` 只用于迁移。板载 SQLite 保存共享记忆，RAM 保留近期对话。独立的 SD 插件处理照片和成品。参见[任务记忆和本机文件](storage.zh-CN.md)。

[生命周期](conversation-lifecycle.zh-CN.md) · [工具](family-tools.zh-CN.md) · [开发](development.zh-CN.md)

## 通话缓冲区归谁管理

[媒体回调](../firmware/platform/esp32/main/rtc_sender.inc)把校验过的 PCMU 包和开场授权放进固定的 [PSRAM 队列](../firmware/core/include/pikoo_pcmu_inbox.hpp)。会话任务每次取一包，先释放接收锁，再解码并重采样。已取消的招呼替换为等时长的静音。挂断后清除积压数据及插值历史。解码无需逐包申请堆内存。

[视频缓冲槽](../firmware/platform/esp32/main/live_frames.inc)在相机、编码和发送任务间交接。编码任务比较缩小后的画面，只有发送任务可以提交新的对照图。每次重新授权都让旧一代画面失效。[时延与用量](usb.zh-CN.md#live-receipts)只保留有界的数值快照，回执不包含照片。
