# Pikoo Plugin SDK v1

**English** | [简体中文](plugin-sdk.zh-CN.md)

The ESP32 Agent owns sessions, memory, tool dispatch and the Live, LLM and Search services. A board profile includes hardware plugins. A plugin can report readiness, receive a local switch change and optionally supply model tools and Skill text. The [volume plugin](../firmware/plugins/volume/volume_plugin.cpp) is the working reference.

## Register a plugin

1. Keep each capability, its chip or bus drivers and optional `SKILL.md` under `firmware/plugins/<id>/`. Drivers share the platform I²C and GPIO interfaces.
2. Register the driver and its dependencies in the [profile resolver](../tools/hardware_profiles.py), select its sources in the [ESP32 build](../firmware/platform/esp32/main/CMakeLists.txt), and bind an instance in the board JSON. Use a plugin-specific filename for embedded Skill text.
3. Add a `pikoo::Plugin` to the ESP startup table `extensions[]`. IDs are unique on the device. Use 1–15 lowercase letters, digits, underscores or hyphens, starting with a letter. The descriptor and referenced state live for the Agent's lifetime.
4. For a model-facing tool, call `register_plugin_tool(backend, plugin, tool)` after `backend.configure(...)` and before starting the session task. Input, transport, indicator and storage plugins can register only device status and switches.

The [C++17 header](../sdk/plugin/include/pikoo_plugin.hpp) identifies the source SDK as `PluginSdkVersion`. The SDK header is outside `firmware/` and can be included without ESP-IDF or Agent internals. The core implements registration. v1 plugins are compiled into the selected firmware and registered explicitly at startup.

| Contract | Plugin supplies |
|---|---|
| `Plugin` | ID, compiled flag, mutable enabled state, readiness probe, optional dependency and switch callbacks, and board startup default |
| `PluginTool` | OpenAI function schema, executor, monotonic clock, optional Skill text and result observer |
| `PluginCall` | Call ID, input JSON and time in milliseconds when the call started |
| Result | JSON object with the actual applied values. Report `applied`, `saved` and a stable `error` such as `invalid_setting` or `hardware_failed` for unsuccessful mutations |

Keep readiness probes fast. USB status reports `absent`, `disabled`, `needs_config`, `connecting`, `unavailable` or `ready`. Only ready tools are published and callable. Registration rejects duplicate tool names. The device persists a switch before invoking `on_change`. Drivers can initialize asynchronously and update readiness later, as microSD does.

In the volume registration, the application supplies the platform clock and body controller to the SDK.

```cpp
pikoo::register_plugin_tool(
    backend, volume_plugin,
    {pikoo::Body::volume_definition(), execute_volume, now, volume_skill});
```

### Reuse or add a chip driver

Change a [board JSON](hardware-profiles.md#add-a-board-profile) when pins, addresses or input roles change, and validate it with the profile resolver. To support a new chip, implement the driver under its capability, register the build dependencies and readiness probe, then bind its parameters to platform bus interfaces. The `volume` tool still checks readiness, applies gain through the selected audio driver and returns actual gain and persistence. Its `SKILL.md` explains how a model calls the tool and interprets the receipt.

Use [host regression](development.md#simulate-a-profile-and-shutter) to test switching a wired driver. The fake camera verifies registration and readiness. The Audio Board `ov5xxx` driver acquires frames in its own worker.

## Device configuration

The profile selects built-in plugins. Private `device.json` provides startup settings and USB can override them. See [Configuration](configuration.md#plugin-switch-precedence) for fields, states and precedence. Plugins retain ownership of hardware preferences such as speaker gain.

## Skill and execution

Write `SKILL.md` to explain when to call a tool, how phrases map to arguments, when to ask a question and how to interpret actual results. The volume Skill maps “a bit louder” to +3 dB and “half” to 50 percent. It explains how to report a limit or a saving failure.

The registrar attaches up to 1024 bytes of Skill text to the matching model tool description. The SDK checks for JSON objects and the executor validates fields, units, ranges and prerequisites. The Agent caps tool arguments at 2 KiB and the SDK caps JSON results at 16 KiB. v1 executors run synchronously on the session task. Longer or user-confirmed workflows belong to device-managed tasks. For example, photo upload requires device confirmation.

Reuse the call ID to prevent repeated relative mutations. Volume reuses the body controller's receipt cache and deduplication. Skills are built from trusted firmware sources. Device code enforces availability, argument bounds and confirmation gates.

## Hardware capabilities

| Plugin ID | Device capability | Model exposure today |
|---|---|---|
| `wifi` | Connectivity, status and clock sync | Transport for core services |
| `audio` | Microphone capture and speaker playback | Audio for Live and session stop or mute actions |
| `volume` | Adjustable persisted speaker gain | `body_set_audio` with a Skill registered through the SDK |
| `display` | Backlight, status, DualEye eyes and pose | `body_set_display` and DualEye `body_perform` actions |
| `button`, `wake` | Physical button or local wake input | Start the shared Agent session |
| `touch`, `rgb` | Touch diagnostics and status lights | Device-side operation |
| `sd` | Mount, unmount and capacity | USB maintenance |
| `camera` | OV5xxx/OV5640 driver on Audio Board. Capture requires the rear review screen | Local voice capture, physical confirmation to send |

Volume is the complete SDK v1 tool and Skill example. Display, eyes and session actions use the established body tool registration. See [Board profiles](hardware-profiles.md) for capabilities and prerequisites.

[Device configuration](configuration.md) · [Board profiles](hardware-profiles.md) · [Volume Skill](../firmware/plugins/volume/SKILL.md)

## Agent 3.0 asynchronous tools

Keep v1 for short synchronous calls. Use `CapabilityRegistry::register_capability` for probes, descriptions, actions, dependencies, permissions and Skills. The registry accepts 32 tools. Start slow work with `register_async_tool`. Keep the session, token, call ID, task sequence and deadline in `ToolTask`. Check `active` on the session task before accessing hardware, then use `complete_tool` or `cancel_tool`. The shutter ends Live and local review verifies the JPEG. No confirmation tool is exposed. See the [device integration](../firmware/platform/esp32/main/agent_tools.inc).
