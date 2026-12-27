# Hardware plugins and Skills

**English** | [简体中文](README.zh-CN.md) · [Documentation](../../docs/README.md)

[Agent Core](../core/README.md) · [Write a plugin](../../docs/plugin-sdk.md) · [Offline examples](../../examples/README.md)

Follow “a little louder” through [`volume`](volume/plugin.json). The [Skill](volume/SKILL.md) suggests a 3 dB change. The [turn policy](../core/include/pikoo_policy.hpp) checks the request. The [executor](volume/plugin.hpp) sends the change to the board and reports the applied value and save status. A Skill describes how to use a capability. Only the executor can change the hardware.

The camera and display provide a local view. The [transport](../../docs/parallel-vision.md#frame-selection) chooses samples for an active call. Saving the K2 frame belongs to the SD path. A plugin or Skill cannot force another upload or mark a photo saved without a file receipt.

## 13 hardware and interaction plugins

Open an ID for the manifest, **Skill** for the model instructions or **C++** for the installer. A dash means the plugin reports state, handles physical input or uses a shared tool. Board names refer to the standard [profiles](../../docs/hardware-profiles.md).

| Source | What to try | Hardware | Tools registered here |
|---|---|---|---|
| [`audio`](../plugins/audio/plugin.json) · [Skill](../plugins/audio/SKILL.md) | Capture voice and play the reply. Check microphone routing with `device_status`. | Both voice boards | — |
| [`wake`](../plugins/wake/plugin.json) · [Skill](../plugins/wake/SKILL.md) | Listen for a local wake phrase while audio is enabled and unmuted. | Both voice boards | — |
| [`volume`](../plugins/volume/plugin.json) · [Skill](../plugins/volume/SKILL.md) · [C++](../plugins/volume/plugin.hpp) | Set gain or a percentage, respect the ceiling and report persistence. | Both voice boards | `body_set_audio` |
| [`button`](../plugins/button/plugin.json) · [Skill](../plugins/button/SKILL.md) | Handle physical gestures with BOOT or K1/K2/K3. A model cannot press a key. | Both voice boards | — |
| [`session`](../plugins/interaction/plugin.json) · [Skill](../plugins/interaction/SKILL.md) · [C++](../plugins/interaction/plugin.hpp) | End a conversation, stop speech or mute the microphone through `body_perform`. | Both voice boards | — |
| [`display`](../plugins/display/plugin.json) · [Skill](../plugins/display/SKILL.md) · [C++](../plugins/display/plugin.hpp) | Change backlight or switch the panel on and off. Audio Board rejects screen-off with `busy` while the camera is active. | Both voice boards | `display_power` · `body_set_display` |
| [`eyes`](../plugins/eyes/plugin.json) · [Skill](../plugins/eyes/SKILL.md) · [C++](../plugins/eyes/plugin.hpp) | Use `body_perform` to blink, change gaze or show an expression. | DualEye | — |
| [`camera`](../plugins/camera/plugin.json) · [Skill](../plugins/camera/SKILL.md) · [C++](../plugins/camera/plugin.hpp) | K1 starts video calls. A K2 tap can save a frame locally. This preset hides the catalog tool. | Audio Board | `camera_control` |
| [`touch`](../plugins/touch/plugin.json) · [Skill](../plugins/touch/SKILL.md) | Browse files and operate maintenance screens. | Audio Board | — |
| [`rgb`](../plugins/rgb/plugin.json) · [Skill](../plugins/rgb/SKILL.md) · [C++](../plugins/rgb/plugin.hpp) | Adjust idle decoration. Active indicators have priority. | Audio Board | `rgb_control` |
| [`sd`](../plugins/sd/plugin.json) · [Skill](../plugins/sd/SKILL.md) | Save and browse signed photos and [authorize writing](../../docs/files.md). Off by default. | Audio Board | — |
| [`wifi`](../plugins/wifi/plugin.json) · [Skill](../plugins/wifi/SKILL.md) | Connect to the chosen endpoints and report connection state. | Voice boards, optional on Core | — |
| [`body`](../plugins/body/plugin.json) · [Skill](../plugins/body/SKILL.md) · [C++](../plugins/body/plugin.hpp) | Read settings and adapt the action list to the available display and audio. | Both voice boards | `body_get_state` · `body_perform` |

## Four services shared by all boards

These modules live under [`firmware/core`](../core/README.md). Availability depends on storage, clock, network and service configuration. All 17 modules together define [20 tools](../../docs/family-tools.md).

| Source | What it does | Tools registered here |
|---|---|---|
| [`device`](../core/device/plugin.json) · [Skill](../core/device/SKILL.md) · [C++](../core/device/plugin.hpp) | Discover capabilities and read measurements or current microphone state. | `device_capabilities` · `device_status` |
| [`memory`](../core/memory/plugin.json) · [Skill](../core/memory/SKILL.md) · [C++](../core/memory/plugin.hpp) | Use shared structured records, a shopping list and a to-do list. | `memory_save` · `memory_search` · `memory_list` · `memory_update` · `memory_forget` · `memory_clear` · `family_list` |
| [`clock`](../core/clock/plugin.json) · [Skill](../core/clock/SKILL.md) · [C++](../core/clock/plugin.hpp) | Read synchronized local time using the configured time zone. | `clock_now` |
| [`search`](../core/search/plugin.json) · [Skill](../core/search/SKILL.md) · [C++](../core/search/plugin.hpp) | Find sources, look up weather and extract public pages when configured. | `web_search` · `weather_forecast` · `read_webpage` |

## Check a plugin on your board

1. Find the board's [JSON](../boards/). The `extensions` map selects physical features. Derived capabilities such as `eyes` depend on the display view. `session` lives in [`interaction/`](interaction/).
2. Inspect `status`, then `agent capabilities` and `agent state` over [USB](../../docs/firmware.md) in muted standby. An installed camera may still need its first probe. A mounted SD card grants no file access.
3. If an action is missing, check [switches](../../docs/configuration.md#plugin-switch-precedence), dependencies and [authorization](../../docs/capabilities.md). The [builder](../../tools/plugin_catalog.py) compiles trusted sources into the firmware. Editing a Skill requires a rebuild.

[Device callbacks](../platform/esp32/main/agent_tools.inc) · [Simulated peripherals](../simulator/plugin_host.hpp) · [Shared drivers](../platform/esp32/drivers/)
