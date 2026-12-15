# Agent 3.0 plugin development

**English** | [简体中文](plugin-sdk.zh-CN.md) · [Capabilities and Skills](../firmware/plugins/README.md) · [Runnable examples](../examples/README.md) · [Documentation](README.md)

## Registration and delivery

```mermaid
flowchart TD
    J["Board profile and build flags"] --> C["Compiled catalog"]
    M["plugin.json + SKILL.md"] --> C
    C --> R["Session installs SDK v1 descriptors"]
    R --> P{"Enabled, dependencies ready?"}
    P -->|No| H["Withhold capability"]
    P -->|Yes| U["Turn policy selects tools and Skills"]
    U --> A["Recheck permission and probe on dispatch"]
    A --> V["Immediate volume receipt"]
    A --> D["Pending camera token"] --> F["Complete or cancel once"]
```

A status-only plugin can expose no model functions. For example, SD readiness can inform the UI while [file permission](files.md) stays with the device. Keep hardware-specific storage paths and raw credentials out of model arguments.

Each plugin ships a `plugin.json`, a `SKILL.md` and, when needed, a `plugin.hpp`. Firmware and host builds generate their catalogs from the same sources. Agent 3.0 identifies the architecture. `PluginSdkVersion = 1` identifies the [C++17 interface](../sdk/plugin/include/pikoo_plugin.hpp). Device JSON has its own `version: 1`.

## Run two examples

Use a concrete request to decide what to implement. For “a bit louder”, the [Skill](../firmware/plugins/volume/SKILL.md) suggests the step, [policy](../firmware/core/include/pikoo_policy.hpp) checks intent and the volume plugin calls the board. For “read this word”, camera work finishes on a later tick. Photo submission requires a separate local confirmation. Both plugins share [Agent Core](../firmware/core/README.md).

With C++17 and ESP-IDF's cJSON available, run this from the repository root. The examples work offline without credentials or a board.

```sh
bash tools/test-local-agent.sh --examples
```

The first receipt moves gain from −6 dB to the example ceiling of −4 dB and reports `applied`, `saved` and `at_limit`. The second arrives after a simulated preview becomes ready. The runner then checks negation, cancellation and timeout. For missing cJSON check `IDF_PATH` or `CJSON_SRC_DIR` in the [example guide](../examples/README.md).

## 1. Declare the capability

Start with the [volume directory](../firmware/plugins/volume). Create these files in `firmware/plugins/<directory>/` for a hardware plugin or `firmware/core/<directory>/` for a core service.

| File | Responsibility |
|---|---|
| [plugin.json](../firmware/plugins/volume/plugin.json) | Unique `id`, positive integer `version`, `description`, `actions`, `dependencies`, `permission` and `tools`. A tool has a single owner. |
| [SKILL.md](../firmware/plugins/volume/SKILL.md) | Describe intent, arguments, prohibited actions and receipts. After board substitution of `@PIKOO_DEFAULT_GAIN_DB@`, use 1–1024 UTF-8 bytes without NUL or blank-only content. |
| [plugin.hpp](../firmware/plugins/volume/plugin.hpp) | Implement `install_<id>(PluginRuntime &, const PluginManifest &)` in `pikoo::plugins` and return registration success. Hyphens become underscores. A known hardware extension that only reports status can omit this file. |

IDs start with a lowercase letter and contain 1–15 lowercase letters, digits, underscores or hyphens. The [generator](../tools/plugin_catalog.py) discovers immediate subdirectories and generates `pikoo_catalog.hpp` in dependency order. Duplicate IDs, duplicate tool owners, missing or circular dependencies and missing or oversized Skills fail the build. Only trusted source files participate. The device cannot install code from SD, USB settings or the network.

## 2. Bind hardware and permissions

1. Describe new chips in the [profile resolver](../tools/hardware_profiles.py), [board JSON](hardware-profiles.md) and [ESP32 build](../firmware/platform/esp32/main/CMakeLists.txt). Drivers handle pins and buses. Shared I/O expanders belong to the platform.
2. For an independent startup switch provide a `Plugin`, enable flag, fast probe and dependency check in [extensions](../firmware/platform/esp32/main/main.cpp). Model the same states in the [simulator](../firmware/simulator/plugin_host.hpp). Keep slow work off the session task. Review [switch precedence](configuration.md#plugin-switch-precedence).
3. Define tool selection and argument checks in [TurnPolicy](../firmware/core/include/pikoo_policy.hpp). Unmatched tool names are denied. Skills and permission labels describe intent. The policy and executor enforce it. Check readiness, ranges and user confirmation again before acting.
4. [PluginRuntime](../firmware/core/include/pikoo_runtime.hpp) configures the backend, installs the catalog and binds the Live summary and per-round Skills. Check its return value. Keep descriptors, probes, Skill text and hooks alive for the session. Limits are 4096 bytes per definition, 2 KiB per call, 512 bytes for body arguments, 16 KiB per JSON object result and 32 entries each for capabilities and tools.

## 3. Synchronous speaker gain

The [production plugin](../firmware/plugins/volume/plugin.hpp) binds its capability and Skill with `r.add` and registers `body_set_audio` through `register_plugin_tool`. `PluginCall` supplies the call ID, arguments and monotonic milliseconds. The executor validates `mode` and `value`. The driver clamps and saves the gain. The [sample](../examples/plugins/volume/plugin.hpp) uses an in-memory device.

“Much louder” maps to `{"mode":"delta_db","value":6}`. Default gain is −24 dB on DualEye and −6 dB on Audio Board. Read `gain_db`, `changed`, `applied` and `saved`. Report a failed save even when playback changed. Leave `PluginTool.skill` empty when the catalog supplies the Skill.

## 4. Asynchronous camera

The [production plugin](../firmware/plugins/camera/plugin.hpp) registers `camera_control` via `r.action` and `register_async_tool`. The sensor can be probed on demand. Voice operation also requires the display, camera worker and voice connection. The [sample](../examples/plugins/camera/plugin.hpp) handles open and close only.

1. Copy the action and retain the `ToolTask` in the start callback. Check `active`, deadline, dependencies and interaction state on the session task before acting. The local deadline is 6500 ms, capped by the enclosing task.
2. The [board adapter](../firmware/platform/esp32/main/agent_tools.inc) waits for a real frame before reporting open. Voice capture requires at least 250 ms of stability. Capture keeps Live open. Report success after the reviewed JPEG renders. Only a physical key or touch can confirm sending. [Photo flow](camera.md)
3. Use `complete_tool` once for normal completion or `cancel_tool` for cancellation. Stale session results are discarded. An active but expired ticket yields `timeout`.

Read the [adapter's receipt](../firmware/platform/esp32/main/agent_tools.inc) before choosing the next action. For `open`, look for `state=preview` and `frame_ready=true`. A successful `capture` reports `state=review` once the matching image is rendered. At that point `frame_ready=false` refers to live preview. The picture is still local. [From confirmation to speech](parallel-vision.md)

The [display Skill](../firmware/plugins/display/SKILL.md) still describes screen-off ending preview. The current Audio Board adapter returns `busy` while the camera is active. Use the receipt. Updating a bundled Skill changes the model input and requires a firmware regression test.

## 5. Verify

```sh
bash tools/test-local-agent.sh --services
PIKOO_SIM_BOARD=waveshare-dualeye-1.28 bash tools/test-local-agent.sh --services
PIKOO_SIM_BOARD=esp32s3-core bash tools/test-local-agent.sh --services
```

The default run exercises the Audio Board service suite and checks all three profiles. A Core-only run checks its catalog and disabled plugins. Core has no Wi-Fi or audio peripherals. Check Skill content on both provider protocols, board differences, tool removal after disabling a plugin and bilingual receipts. The simulator never captures or uploads photos. During [hardware validation](development.md), record physical readback, saving, cancellation and review separately.
