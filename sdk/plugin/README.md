# Pikoo plugin SDK v1 · Agent 3.0

[English guide](../../docs/plugin-sdk.md) · [中文开发指南](../../docs/plugin-sdk.zh-CN.md) · [C++17 header](include/pikoo_plugin.hpp) · [Agent implementation](../../firmware/core/pikoo_plugin.cpp)

The header defines the source API. Firmware supplies registration and completion. Keep the plugin descriptor and probe state alive for the Agent lifetime. Register after backend configuration, before session work starts.

头文件定义源码接口，固件提供注册与完成逻辑。插件描述符和探测状态应与 Agent 同寿命，在后端配置之后、会话任务开始前注册。

| Contract / 接口 | Example / 示例 |
|---|---|
| `Plugin`, `PluginTool`, `PluginCall` | [Volume / 同步音量](../../firmware/plugins/volume/volume_plugin.cpp) · [Skill](../../firmware/plugins/volume/SKILL.md) |
| `CapabilityRegistry`, `Capability` | [State, actions and permissions / 状态、动作与授权](../../firmware/platform/esp32/main/agent_tools.inc) |
| `ToolTask`, `register_async_tool`, `complete_tool`, `cancel_tool` | [Camera / 异步相机](../../firmware/platform/esp32/main/agent_tools.inc) · [Policy and cancellation tests / 授权与取消测试](../../firmware/tests/agent_v3_test.cpp) |

[Simulate a profile](../../docs/development.md#simulate-a-profile-and-shutter) · [无板模拟](../../docs/development.zh-CN.md#无板模拟硬件配置与快门)
