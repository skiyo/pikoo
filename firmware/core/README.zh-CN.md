# ESP32-S3 上的 Agent Core

[English](README.md) | **简体中文** · [文档目录](../../docs/README.zh-CN.md)

**Agent Core** 是每块 Pikoo 板卡共用的 C++ 运行时。[ESP32-S3 Core 最小板](../../docs/local-agent.zh-CN.md)是一种板型，适合在不接麦克风、相机或屏幕的情况下验证同一套存储和 USB 接口。

[画面取样](include/pikoo_scene_sampler.hpp)、[音频队列](include/pikoo_pcmu_inbox.hpp)与[用量回执](include/pikoo_live_usage.hpp)是可单独测试的 C++ 逻辑，由 ESP32 传输层管理运行状态。主机测试无需相机和密钥。只有[圆板视频配置](../../docs/parallel-vision.zh-CN.md)启用 WebRTC 路径。

## Core 怎么处理一次请求

假设孩子刚刚聊到上海，接着问“明天会下雨吗？”

1. [Live](pikoo_agent.cpp) 处理语音事件，会话将任务委派给[推理后端](pikoo_backend.cpp)。通过 USB 使用 `agent ask` 可以直接发起文本任务。
2. [上下文选择](memory/context.inc)可以提供最近提到的城市。若对话未指定城市，天气工具依次使用私有配置和记忆里的默认城市。没有依据时需要追问。已有记录和过去的回答不能授权新的动作。
3. [运行时](include/pikoo_runtime.hpp)提供当前能力与 Skill。[策略](include/pikoo_policy.hpp)筛选推理服务可选的工具，执行前再核对具体参数和可用性。
4. [天气执行器](search/tools.inc)依据校准的日期和指定城市查询。后端检查来源，返回结果或失败原因。插话会取消尚未完成的任务，已经生效的修改会保留。

语音和模型推理由配置的服务提供。设备管理会话、任务顺序、授权检查、硬件调用和本地存储。[执行时序](../../docs/agent-execution.zh-CN.md) · [隐私](../../SECURITY.zh-CN.md)

## 四个核心服务

| 模块 | 职责 | 使用前核对 |
|---|---|---|
| [设备](device/plugin.hpp) · [Skill](device/SKILL.md) | `device_capabilities` 列出动作与依赖，`device_status` 读取实时状态。 | 通过 [USB](../../docs/firmware.zh-CN.md) 对比能力与当前状态。 |
| [记忆](memory/tools.inc) · [Skill](memory/SKILL.md) | 六个 `memory_*` 工具和 `family_list`。[结构化记录与清单](../../docs/context-memory.zh-CN.md)保存在板载 SQLite。 | 修改需要存储可写。清空需要明确确认。 |
| [时钟](clock/tools.inc) · [Skill](clock/SKILL.md) | `clock_now` 给出本地日期、星期和时间。 | 检查校时和时区。 |
| [检索](search/tools.inc) · [Skill](search/SKILL.md) | `web_search`、`weather_forecast` 及可选的 `read_webpage`。 | 检查 Wi-Fi 和服务凭证。天气要确认城市、日期，读取网页还需要兼容的提取端点。 |

## 硬件如何接入 Core

[目录生成器](../../tools/plugin_catalog.py)把 13 个服务工具和 7 个硬件工具接到同一套运行时。[插件注册表](pikoo_plugin.cpp)读取探针状态并跟踪异步任务。单块板实际提供的工具可能更少。可以先把[音量与相机样例](../../examples/README.zh-CN.md)与[正式硬件插件](../plugins/README.zh-CN.md)对照，再[接入自己的能力](../../docs/plugin-sdk.zh-CN.md)。

## Live 视频边界

[圆板传输层](../../docs/parallel-vision.zh-CN.md)只接收本轮授权的取景样本。Live 在同一通话中回答视觉问题。设备不单独发起识图请求、不归档画面、不逐帧生成记忆。共享视觉辅助代码用于主机兼容性测试。保留现有 SQLite 照片关联和签名相册访问。

## 从执行结果追到持久化

[召回与维护](memory/recall.inc)负责筛选记录并构造回复。[SQLite 实现](pikoo_store.cpp)管理表结构和事务，[Flash 任务](../platform/esp32/main/flash_memory.cpp)串行访问数据库。接收迟到的摘要前先核对经历修订号，报告保存成功前检查提交回执。[完整作品](../../docs/files.zh-CN.md)有独立的 SD 队列和确认规则。文件失败时记忆链路仍可用。
