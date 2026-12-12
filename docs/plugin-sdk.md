# Plugin SDK v1 for Agent 3.0

**English** | [简体中文](plugin-sdk.zh-CN.md) · [Documentation](README.md)

The [C++17 header](../sdk/plugin/include/pikoo_plugin.hpp) keeps `PluginSdkVersion = 1`. Agent 3.0 adds capability descriptions and asynchronous tools to the existing synchronous API. Plugins compile into firmware and register at startup. [Architecture](architecture.md) · [Working source examples](../sdk/plugin/README.md)

## Choose the right extension point

| Goal | Change |
|---|---|
| Wire supported parts differently | [Board JSON](hardware-profiles.md), including bus, pins, roles and defaults |
| Add a chip for an existing feature | Driver under `firmware/plugins`, resolver and platform build list. Keep tool names stable. |
| Report a hardware capability | Register a `Plugin` and `Capability` with a fast state probe |
| Apply an immediate change | `register_plugin_tool`, as in [Volume](../firmware/plugins/volume/volume_plugin.cpp) |
| Wait for a device event | `register_async_tool` and a session-owned `ToolTask`, as in [Camera](../firmware/platform/esp32/main/agent_tools.inc) |

## 1. Register state and actions

1. Add the driver and plugin to [profile resolution](../tools/hardware_profiles.py) and the [ESP32 build](../firmware/platform/esp32/main/CMakeLists.txt). Bind the device in the board JSON. Keep hardware addresses out of model instructions.
2. Register `Plugin` in the [extension list](../firmware/platform/esp32/main/main.cpp). IDs use 1–15 lowercase letters, digits, underscores or hyphens, starting with a letter. Keep the descriptor, enabled flag, callbacks and referenced state alive for the Agent lifetime.
3. Set compiled status, default enablement, `probe` and optional dependency and change callbacks. Keep probing fast. Schedule slow work on a worker, then let the session observe its state. See [switch precedence](configuration.md#plugin-switch-precedence).
4. After `backend.configure` resets the tool registry, register capabilities and tools before session work starts. `CapabilityRegistry::register_capability` takes an ID, description, JSON arrays for actions and dependencies, state probe, optional Skill, plugin pointer, version and permission label. Reject duplicate IDs. The capability and tool registries each hold up to 32 entries.

For every new action, define its [authorization checks](../firmware/core/include/pikoo_policy.hpp) for both schema filtering and concrete arguments. The policy's fallback for unfamiliar names is permissive. A permission label or a Skill cannot enforce an action boundary. Also validate input and recheck the hardware inside the executor.

## 2. Volume · synchronous execution

“Much louder” maps to `{"mode":"delta_db","value":6}` in the [Volume Skill](../firmware/plugins/volume/SKILL.md). The [registration wrapper](../firmware/plugins/volume/volume_plugin.cpp) supplies the schema, executor, monotonic clock and Skill. Here is the equivalent call without the optional observer.

```cpp
pikoo::register_plugin_tool(
    backend, volume_plugin,
    {pikoo::Body::volume_definition(), execute_volume, now, volume_skill});
```

The SDK requires a compiled plugin, an executor, a clock and a description. It appends up to 1024 bytes of Skill text to the tool description. Check the registration result. The same readiness probe runs during tool selection and dispatch. `PluginCall` exposes `id`, `arguments` and millisecond `now`. Copy any needed values before returning.

The [body controller](../firmware/plugins/body/include/pikoo_body.hpp) checks one mode, bounds and call ID. The [gain driver](../firmware/plugins/volume/volume_extension.cpp) applies the ceiling and saves the preference. Compare `gain_db`, `changed`, `applied` and `saved`. A persistence failure after application must appear in the result. Test duplicate IDs, a changed argument on retry, disabled volume and a value at the limit.

## 3. Camera · asynchronous execution

Follow `register_agent_tools` and `tick_device_action` in [the ESP32 implementation](../firmware/platform/esp32/main/agent_tools.inc). The camera uses a capability Skill and an async executor. Its [Skill](../firmware/plugins/camera/SKILL.md) describes local capture. The [photo state machine](../firmware/plugins/interaction/photo_flow.hpp) owns the confirmation transition.

1. Supply a nonblocking availability check, a positive timeout and a start callback. On Audio Board, opening requires a ready display, active voice and a detected or probeable camera. Save the `ToolTask` and copy the action string.
2. On the session task, check `ticket.active(backend)` **and** the deadline before acting. The active check compares session, token, task sequence and cancellation state. It does not check elapsed time. Recheck screen and network conditions.
3. A visible frame completes `open`. For a voice shutter, wait for a stable view for at least 250 ms. Capture ends the originating Live scope. Only a JPEG displayed for review proves capture. No model tool can send the image. [Review workflow](camera.md)
4. For an ordinary completion call `complete_tool` once, or `cancel_tool` while the ticket is current. Discard stale results. A late completion becomes `timeout` if the ticket is still active. Test cancellation, duplicate completion and a response from an earlier session.

## 4. Validate before enabling a tool

Function definitions fit within 4096 bytes. The backend accepts up to 2 KiB of arguments, the body controller up to 512 bytes. Return a JSON object up to 16 KiB. Keep Skill text in the appropriate embedded file. Use short positive, negated, conditional and quoted requests in both languages. Confirm that late callbacks and repeated writes cannot duplicate an action.

[SDK implementation](../firmware/core/pikoo_plugin.cpp) · [Host tests](../firmware/tests/agent_v3_test.cpp) · [Build and simulate](development.md) · [Tool catalog](family-tools.md)
