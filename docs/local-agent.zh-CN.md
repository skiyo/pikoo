# 设备 Agent 参考

[English](local-agent.md) | **简体中文**

完整设计从[架构](architecture.zh-CN.md)开始。所有板型都包含会话、持久记忆、搜索和工具执行。配置的服务负责推理，未配置 Live 时也能通过 USB 访问本地记忆。

- [配置](configuration.zh-CN.md)：地址与协议要求。
- [工具](family-tools.zh-CN.md)：校验后的本地操作和检索。
- [记忆](context-memory.zh-CN.md)：持久化与容量。
- [生命周期](conversation-lifecycle.zh-CN.md)：取消、静音和重连。
- [开发](development.zh-CN.md)：共享核心与测试。
- [板型与外设](hardware-profiles.zh-CN.md) 列出了硬件与 USB 文本入口。
