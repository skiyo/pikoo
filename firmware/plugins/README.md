# Agent 3.0 plugins and Skills · 插件与 Skill

[Developer guide](../../docs/plugin-sdk.md) · [中文开发指南](../../docs/plugin-sdk.zh-CN.md) · [Examples](../../examples/README.md) · [运行样例](../../examples/README.zh-CN.md)

Each ID links to a manifest. A dash means the capability reports state or shares an executor such as `body_perform`. The [catalog builder](../../tools/plugin_catalog.py) binds status-only hardware to its board probe. Core services live in [firmware/core](../core). Shared bus helpers live in [platform drivers](../platform/esp32/drivers).

点击 ID 查看声明。工具列的横线表示只报告状态，或由 `body_perform` 等工具统一执行。只读硬件通过板型探针注册。核心服务与硬件插件共用目录生成器。共享的总线辅助代码放在平台驱动层。

| ID | Capability / 能力 | Skill & code / 说明与实现 | Owned tools / 注册工具 |
|---|---|---|---|
| [`wifi`](../plugins/wifi/plugin.json) | 网络 / Network connection | [Skill](../plugins/wifi/SKILL.md) | — |
| [`audio`](../plugins/audio/plugin.json) | 麦克风与扬声器 / Microphone and speaker | [Skill](../plugins/audio/SKILL.md) | — |
| [`wake`](../plugins/wake/plugin.json) | 本地唤醒 / Local wake detector | [Skill](../plugins/wake/SKILL.md) | — |
| [`button`](../plugins/button/plugin.json) | 实体键 / Physical keys | [Skill](../plugins/button/SKILL.md) | — |
| [`touch`](../plugins/touch/plugin.json) | 触控 / Touch input | [Skill](../plugins/touch/SKILL.md) | — |
| [`sd`](../plugins/sd/plugin.json) | 存储卡 / Removable storage | [Skill](../plugins/sd/SKILL.md) | — |
| [`volume`](../plugins/volume/plugin.json) | 音量 / Speaker gain | [Skill](../plugins/volume/SKILL.md) · [C++](../plugins/volume/plugin.hpp) | `body_set_audio` |
| [`camera`](../plugins/camera/plugin.json) | 相机与本地复核 / Local viewfinder and camera, physical confirmation for vision | [Skill](../plugins/camera/SKILL.md) · [C++](../plugins/camera/plugin.hpp) | `camera_control` |
| [`display`](../plugins/display/plugin.json) | 屏幕与背光 / Screen power and brightness | [Skill](../plugins/display/SKILL.md) · [C++](../plugins/display/plugin.hpp) | `display_power` · `body_set_display` |
| [`rgb`](../plugins/rgb/plugin.json) | 装饰灯环 / Decorative ring | [Skill](../plugins/rgb/SKILL.md) · [C++](../plugins/rgb/plugin.hpp) | `rgb_control` |
| [`eyes`](../plugins/eyes/plugin.json) | 眼睛与表情 / Rendered eyes | [Skill](../plugins/eyes/SKILL.md) · [C++](../plugins/eyes/plugin.hpp) | — |
| [`session`](../plugins/interaction/plugin.json) | 语音会话 / Voice conversation | [Skill](../plugins/interaction/SKILL.md) · [C++](../plugins/interaction/plugin.hpp) | — |
| [`body`](../plugins/body/plugin.json) | 身体状态和动作 / Body state and supported actions | [Skill](../plugins/body/SKILL.md) · [C++](../plugins/body/plugin.hpp) | `body_get_state` · `body_perform` |
| [`memory`](../core/memory/plugin.json) | 家庭记忆和清单 / Explicit household records and lists | [Skill](../core/memory/SKILL.md) · [C++](../core/memory/plugin.hpp) | `memory_save` · `memory_search` · `memory_list` · `memory_update` · `memory_forget` · `memory_clear` · `family_list` |
| [`search`](../core/search/plugin.json) | 网络检索与天气 / Sourced web and weather lookup | [Skill](../core/search/SKILL.md) · [C++](../core/search/plugin.hpp) | `web_search` · `weather_forecast` · `read_webpage` |
| [`clock`](../core/clock/plugin.json) | 时钟 / Synchronized local time | [Skill](../core/clock/SKILL.md) · [C++](../core/clock/plugin.hpp) | `clock_now` |
| [`device`](../core/device/plugin.json) | 设备能力与状态 / Device capabilities and current status | [Skill](../core/device/SKILL.md) · [C++](../core/device/plugin.hpp) | `device_capabilities` · `device_status` |

The [runtime](../core/include/pikoo_runtime.hpp) installs these modules for the board. An available or on-demand capability contributes its Skill to reasoning requests. A tool also needs a working executor, its dependencies and permission for this turn. [Device hooks](../platform/esp32/main/agent_tools.inc) and [simulated peripherals](../simulator/plugin_host.hpp) supply different execution environments. A camera request cannot authorize an upload.

[运行时](../core/include/pikoo_runtime.hpp)为板型安装这些模块。就绪或可按需探测的能力将 Skill 提供给推理请求。工具还受执行器、依赖和[当轮授权](../core/include/pikoo_policy.hpp)限制。查看[设备适配](../platform/esp32/main/agent_tools.inc)与[模拟外设](../simulator/plugin_host.hpp)了解回执来源。语音请求不能代替照片上传前的本地确认。
