# 跟踪 Agent 3.0 的一次任务

[English](agent-execution.md) | **简体中文** · [文档目录](README.zh-CN.md)

孩子说**“声音大一点，再关掉屏幕。”** 语音板上，[`volume`](../firmware/plugins/volume/SKILL.md) 提示小幅增加增益，[`display`](../firmware/plugins/display/SKILL.md) 区分临时熄屏与调低亮度。[Agent Core](../firmware/core/README.zh-CN.md) 逐项检查动作并交付回执。下面跟踪一次可能的执行过程。

```mermaid
sequenceDiagram
    participant V as Live
    participant A as Agent
    participant R as LLM
    participant T as 工具注册表
    participant H as 硬件插件
    A->>V: 连接时提供能力摘要
    V->>A: 转写与委派
    A->>R: 上下文、可用工具与 Skill
    R-->>A: body_set_audio delta_db +3
    A->>T: 核对最新请求和参数
    T->>H: 复查音量状态并调节增益
    H-->>A: 实际增益、生效与保存结果
    A-->>V: 已验证的进度
    A->>R: 工具回执和更新后的可选工具
    R-->>A: display_power off
    A->>T: 核对授权及屏幕就绪状态
    T->>H: 启动限时任务
    alt 任务仍有效且屏幕已关闭
        H-->>A: applied true
    else 圆板相机正在使用
        H-->>A: busy，保留相机和通话
    else 到达截止时间
        H-->>A: timeout
    end
    A->>R: 提交回执
    R-->>A: 汇总结果
    A-->>V: 附带回执的最终答复
```

熄屏返回 `busy` 时，应告诉用户音量已调好，并说明屏幕为何仍亮着。保留第一次操作的结果，避免重复调节。先关相机才能熄屏。

“帮我读一下标签”也有几个不同的结果。[相机工具](plugin-sdk.zh-CN.md#4-异步相机)可以报告照片已显示，正在等待复核。只有用户重新按键或触屏确认后才能发送。[视觉任务和 Live](parallel-vision.zh-CN.md)分别处理文字和播报。

## 从一句话到完整作品

“把昨天试飞雨燕的过程写成记录。”此例使用已配置 LLM 并授权存储卡的圆板。下图跟踪数据如何跨模块传递。

```mermaid
sequenceDiagram
    participant L as Live
    participant A as Agent Core
    participant M as SQLite
    participant R as LLM
    participant F as 文件服务
    L->>A: 本轮请求
    A->>M: 检索可引用的经历
    M-->>A: 相关目标和进度
    alt 多个候选
        A-->>L: 询问是哪一架
    else 线索充分
        A->>R: 相关上下文与写作请求
        R-->>A: 标题与完整正文
        A->>F: 核对任务令牌和挂载代次
        F-->>A: 保存成功或失败
        A-->>L: 交付回答和实际保存结果
        opt 有值得保留的已播内容
            A->>M: 提交简短进度
        end
    end
```

[WorkProduct](../firmware/core/pikoo_backend.cpp) 传递标题和正文，文件服务决定路径。打断时文件可能已经提交，请先查再重试。只有已确认播放的内容可以形成[自动经历](context-memory.zh-CN.md)。[作品库](files.zh-CN.md)可独立打开原文。

## 1. 什么会进入任务

- **语音。** Live 连接时收到精简能力摘要。会话合并转写片段，身体动作候选等待 2.5 秒静默窗口，以便纳入后半句的否定或引用。关键词用于选择推理任务，调用仍需授权。
- **USB。** 静音待机的 `agent ask` 进入后端文本任务，`agent memory` 直接操作本地存储。按键与触屏由交互预设处理，模型不能模拟 K1 的复核确认。
- **上下文。** 后端读取最新用户发言。相关家庭记录可以作为不可信参考文本加入，先前提到的城市可用于天气查询。模型旧答复和存储内容都不能为新动作授权。

## 2. 工具调用怎样执行

每轮推理重新生成可用工具定义，应用[本轮授权策略](capabilities.zh-CN.md)并加入当前 Skill。Responses 和 Chat Completions 的消息格式不同，共用执行器。派发时解析 JSON，结合最新发言复查具体操作与可用性，执行器继续检查取值范围和设备状态。一次回复中的多个调用也按顺序处理。

假设当前 −6 dB，上限 −4 dB，请求增加 3 dB 实际只能到 −4 dB。除 `applied`、`saved` 外还要看 `changed` 和 `at_limit`。保存失败时当前音量仍可能已变大，重启后才恢复。第二步失败不会撤销已完成的第一步。[工具参考](family-tools.zh-CN.md)

## 3. 时限与取消

| 作用范围 | 上限 |
|---|---|
| 一次后端委派 | 最多 4 轮模型调用，每次响应最多 4 个工具调用。常规总时限 30 秒，设备授权路径的天气请求为 60 秒。 |
| 搜索或提取 | 常规 8 秒，天气检索 28 秒，均不超过任务剩余时间 |
| 屏幕或相机异步控制 | 快门前最多 6.5 秒，拍摄限时 18 秒，另留 500 毫秒显示，均受任务总时限约束。 |
| [复核与识图](camera.zh-CN.md) | 复核不限时，已有语音继续。网络准备 20 秒，派发后识图 25 秒。 |

插话会使未完成任务失效，并切换播放代次。过期或已失效的 [ToolTask](plugin-sdk.zh-CN.md) 无法再次提交有效结果。播报中断先读状态再重试。换新调用 ID 可能再次执行相对调节。

[会话](../firmware/core/pikoo_agent.cpp) · [推理与调度](../firmware/core/pikoo_backend.cpp) · [设备动作](../firmware/platform/esp32/main/agent_tools.inc)
