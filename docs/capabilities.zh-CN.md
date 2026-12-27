# 能力发现与授权

[English](capabilities.md) | **简体中文** · [文档目录](README.zh-CN.md)

依次核对四个问题。**已编入吗？** 查看[板型](hardware-profiles.zh-CN.md)。**已开启吗？** 检查[覆盖顺序](configuration.zh-CN.md)。**现在可用吗？** 查看实时硬件探测。**这一轮允许吗？** 核对最新请求、参数和必要的本机确认。服务已连接、记忆中的指令或打开的开关都不能代替授权。

**“这块板支持相机吗？”** 先查设备能力。**“相机已经打开了吗？”** 再读当前状态。板上有相机时也可能尚未取到画面。

| 要查什么 | 模型工具 | 静音待机的原始串口命令 |
|---|---|---|
| 有哪些动作和依赖？ | `device_capabilities` | `agent capabilities` |
| 当前设备在做什么？ | `device_status` | `agent state` |
| 具体镜像和插件是什么？ | 查 USB 诊断 | `status` |

通过[原始串口](firmware.zh-CN.md)读取 `PIKOO_DEVICE`。静音待机的查询反映当时的状态。进入语音会话后，麦克风和网络状态可能不同。

视频授权和传输结果要分别核对。红色相机表示本次取景已向本地发送端提交过画面。授权仍有效时，也可能跳过重复画面。再看[接收报告](usb.zh-CN.md#live-receipts)，并用刚换上的细节检验理解效果。

## 模型能看到什么

例如，[相机声明](../firmware/plugins/camera/plugin.json)为适用的适配器列出 `open`、`close` 和 `status`。[Skill](../firmware/plugins/camera/SKILL.md) 说明相机边界。目录条目本身不授予本次会话权限。

授权检查依据最近一句话和具体动作。Pikoo 无法凭声音分辨家长和孩子。建议由大人管理设备设置与 USB 接口。

完整快照提供 `compiled`、`enabled`、`configured`、`ready`、`state`、`actions`、`dependencies`、`permission`、`version` 和 `description`。不可用能力的动作列表可能为空。精简快照及能力 Skill 只纳入 `ready` 和可按需探测的 `not_probed` 项。权限标签描述用途，实际检查由[策略](../firmware/core/include/pikoo_policy.hpp)和执行器负责。

```mermaid
flowchart TD
    R["已注册的工具"] --> V{"本轮可用？"}
    V -->|否| H["本轮不提供"]
    V -->|是| U{"用户最新发言允许此工具？"}
    U -->|否| H
    U -->|是| L["模型提出参数"]
    L --> G{"具体操作获准且仍可用？"}
    G -->|否| D["拒绝或报告不可用"]
    G -->|是| X["执行器校验并返回结果"]
```

## 解读探测结果

- `absent` 表示未编入，`disabled` 可能是自身开关或依赖被停用。先查[开关优先级](configuration.zh-CN.md#插件开关的生效顺序)，再决定是否重新构建。
- `needs_config`、`connecting`、`unavailable` 对应不同阶段。即使为 `ready`，也不能证明服务鉴权或实际接线已通过验证。缺少音量字段不等于音量为零。`card_mounted:false` 也不能证明没插卡。
- `not_probed` 表示尚未取得探测结果。屏幕上有画面也可能只有本机取景。
- 圆板只有[实体按键](camera.zh-CN.md)能发起共享。此预设不向模型开放 `camera_control`。

## 对照正反指令

| 发言 | 预期边界 |
|---|---|
| “声音大一点”与“不要把声音调大” | 只有肯定请求可授权调整音量 |
| “打开摄像头”与“翻译‘打开摄像头’” | 圆板两者均不启用镜头。后者只翻译。 |
| “清空记忆”与“确认清空记忆” | 清空需明确确认并传入 `confirmed:true`。只在可丢弃数据上测试。 |

以上示例说明规则的检查范围。真实转写与意图识别可能出错。网页、图像、模型旧答复和存储记忆仅供参考，不能提供授权。[主机授权用例](../firmware/tests/agent_v3_test.cpp) · [执行过程](agent-execution.zh-CN.md)
