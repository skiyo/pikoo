# Pikoo Plugin SDK v1

**English** | [简体中文](plugin-sdk.zh-CN.md)

The ESP32 Agent owns sessions, memory, tool dispatch and the Live, LLM and Search services. A board profile includes hardware plugins. A plugin can report readiness, receive a local switch change and optionally supply model tools and Skill text. The [volume plugin](../firmware/plugins/volume/volume_plugin.cpp) is the working reference.

## Register a plugin

1. Put the plugin interface, implementation and optional `SKILL.md` in `firmware/plugins/<id>/`. Keep board wiring and shared I²C integration in `firmware/boards`.
2. Set build options and dependencies in [board-profile.cmake](../firmware/boards/profiles.cmake) and assemble the selected plugin sources in the [ESP32 CMake entry point](../firmware/platform/esp32/main/CMakeLists.txt). Embed any Skill as text under a plugin-specific filename to avoid duplicate linker symbols.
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

## Device configuration

The board profile and build flags decide what is present. The private `device.json` installed over USB can set startup preferences for included hardware. This file can be used for local development without model services.

```json
{
  "version": 1,
  "plugins": {
    "volume": {"enabled": true},
    "sd": {"enabled": false}
  }
}
```

`plugins` is optional and supports up to 16 IDs with one boolean `enabled` setting each. A configuration can be shared between boards. Omitted drivers report `absent`. Wi-Fi credentials remain in `wifi`. `live`, `llm` and `search` configure core services.

After checking build availability, the device uses the USB override in NVS, then the startup setting in `device.json`, then the board default. `extension volume on` and `extension volume off` persist an override. `extension volume default` clears it. Hardware-specific preferences can use private NVS keys, including the existing volume gain key.

## Skill and execution

Write `SKILL.md` to explain when to call a tool, how phrases map to arguments, when to ask a question and how to interpret actual results. The volume Skill maps “a bit louder” to +3 dB and “half” to 50 percent. It explains how to report a limit or a saving failure.

The registrar attaches up to 1024 bytes of Skill text to the matching model tool description. The SDK checks for JSON objects and the executor validates fields, units, ranges and prerequisites. The Agent caps tool arguments at 2 KiB and the SDK caps JSON results at 16 KiB. v1 executors run synchronously on the session task. Longer or user-confirmed workflows belong to device-managed tasks. For example, photo upload requires device confirmation. Camera support is still pending.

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
| `camera` | Reserved for capture, preview and confirmation | Pending |

All existing hardware switches use SDK descriptors. Volume is the v1 tool and Skill example. Display and session actions still use their established tool registration.

[Device configuration](configuration.md) · [Board profiles](hardware-profiles.md) · [Volume Skill](../firmware/plugins/volume/SKILL.md)
