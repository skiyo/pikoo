# Pikoo Plugin SDK v1

The public C++17 header is [pikoo_plugin.hpp](include/pikoo_plugin.hpp). It defines plugin state, tool descriptors and the registration entry point. Plugin code can include the header directly. The Agent provides the registration implementation when linked into firmware. Implementations and their Skill text live under `firmware/plugins/`. Keep wiring and defaults in board JSON under `firmware/boards/`. Platform bus access lives under `firmware/platform/esp32/`. A chip driver serves a capability, and tool definitions use the stable capability contract. [Development and simulation](../../docs/development.md#simulate-a-profile-and-shutter) · [插件 SDK](../../docs/plugin-sdk.zh-CN.md)

- [Plugin SDK and configuration](../../docs/plugin-sdk.md)
- [插件 SDK 与配置](../../docs/plugin-sdk.zh-CN.md)
- [Volume reference plugin](../../firmware/plugins/volume) · [Bundled Skill](../../firmware/plugins/volume/SKILL.md)

设备侧接口由 Agent 内核实现。插件目录保留驱动与 Skill，板型目录记录接线与默认开关。
