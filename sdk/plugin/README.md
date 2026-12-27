# Pikoo Agent 3.0 plugin SDK · 插件开发

[Documentation](../../docs/README.md) · [文档目录](../../docs/README.zh-CN.md) · [English guide](../../docs/plugin-sdk.md) · [中文指南](../../docs/plugin-sdk.zh-CN.md) · [Examples](../../examples/README.md) · [可运行样例](../../examples/README.zh-CN.md)

When implementing a camera consumer, follow the [bounded sample lifecycle](../../docs/parallel-vision.md#frame-selection). Preserve the user's right to stop sharing at any time.

实现相机数据消费者时，遵循[取样生命周期](../../docs/parallel-vision.zh-CN.md#frame-selection)。用户随时挂断都应立即撤销画面授权。

[Agent Core](../../firmware/core/README.md) accepts a board probe, a manifest and a Skill for each hardware capability. Start with [a speaker](../../examples/plugins/volume/) for an immediate result or [a viewfinder](../../examples/plugins/camera/) for a result delivered later.

[Agent Core 中文说明](../../firmware/core/README.zh-CN.md)介绍硬件探针、插件声明和 Skill 如何接入设备。即时回执从[扬声器样例](../../examples/plugins/volume/)开始，异步回执从[取景器样例](../../examples/plugins/camera/)开始。

Agent 3.0 uses the [C++17 SDK v1](include/pikoo_plugin.hpp). Every [production capability](../../firmware/plugins/README.md) has a manifest and a Skill. The build generates the catalog. The session task installs it and checks ownership of each tool. Keep descriptors, probes and callbacks alive for the session.

Agent 3.0 采用 [C++17 SDK v1](include/pikoo_plugin.hpp)。每项[正式能力](../../firmware/plugins/README.zh-CN.md)都有声明和 Skill。构建时生成目录，会话任务安装插件并核验工具归属。描述符、探针和回调需要在整个会话期间有效。

| Contract / 接口 | Source / 源码 |
|---|---|
| `PluginManifest`, `CapabilityRegistry` | [Build / 构建](../../tools/plugin_catalog.py) · [Runtime / 运行时](../../firmware/core/include/pikoo_runtime.hpp) · [Registry / 注册表](../../firmware/core/pikoo_plugin.cpp) |
| `Plugin`, `PluginTool`, `PluginCall` | [Volume / 音量](../../firmware/plugins/volume/plugin.hpp) · [Skill](../../firmware/plugins/volume/SKILL.md) |
| `ToolTask`, `register_async_tool`, `complete_tool`, `cancel_tool` | [Camera / 相机](../../firmware/plugins/camera/plugin.hpp) · [Skill](../../firmware/plugins/camera/SKILL.md) · [Session task / 会话任务](../../firmware/platform/esp32/main/agent_tools.inc) |
| `TurnPolicy` | [Authorization / 授权](../../firmware/core/include/pikoo_policy.hpp) · [Tests / 测试](../../firmware/tests/agent_v3_test.cpp) |

Run from the repository root after [setup](../../examples/README.md). 按[样例说明](../../examples/README.zh-CN.md)准备环境后，在仓库根目录运行。

```sh
bash tools/test-local-agent.sh --examples
```
