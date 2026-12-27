# Agent 3.0 tool reference

**English** | [简体中文](family-tools.zh-CN.md) · [Documentation](README.md)

**Reference for model functions.** A [USB command](usb.md) and a model function have different callers and permissions. A model cannot trigger K2, save a photo or choose a file path. A finished text document crosses the [work handoff](agent-execution.md) as structured output. There is no general file tool. Use disposable examples for all mutations.

Use this reference to trace a [spoken request](../README.md#what-pikoo-can-do) to a model function and its receipt. [Agent Core](../firmware/core/README.md) contributes 13 functions. [Hardware plugins](../firmware/plugins/README.md) contribute 7. Availability changes by board, state and [latest request](capabilities.md). [USB](firmware.md) has its own syntax. Use disposable data when trying a write or delete operation.

| I want to… | Check the owning module |
|---|---|
| Inspect a device or recall a preference | [Device](../firmware/core/device/plugin.hpp) · [Memory](../firmware/core/memory/tools.inc) |
| Adjust the speaker or screen | [Volume](../firmware/plugins/volume/plugin.hpp) · [Display](../firmware/plugins/display/plugin.hpp) |
| Wink, end a session, light the ring or open the camera | [Body](../firmware/plugins/body/plugin.hpp) · [RGB](../firmware/plugins/rgb/plugin.hpp) · [Camera](../firmware/plugins/camera/plugin.hpp) |
| Resolve a date or check a forecast | [Clock](../firmware/core/clock/tools.inc) · [Search](../firmware/core/search/tools.inc) |

For “Can you see my drawing?”, use the call’s current visual context if available. The device tools cannot demand a fresh video frame, change the sampling cadence or upload a K2 file. To troubleshoot a delay, an adult can read [USB network counters](usb.md#live-receipts).

## Read the device

| Tool and example | Conditions and example arguments | Receipt or failure |
|---|---|---|
| `device_capabilities`<br>What can you do? | Read only, all profiles.<br>`{}` | `capabilities` keyed by ID. Check `state` if actions are empty. |
| `device_status`<br>Is the microphone active? | Read only, all profiles.<br>`{}` | `microphone` is `off`, `local_wake` or `live`. Hardware-specific fields may be absent. |
| `body_get_state`<br>What is the brightness? | Read only. Ready audio or display.<br>`{}` | Session and available gain, brightness, expression and gaze. Missing readings are unknown. |

`device_capabilities` describes the available actions, permissions and dependencies. `device_status` reads measurements such as `screen_visible`, `network` and `card_mounted`. For a failed probe, check [raw USB output](firmware.md) before assuming a capability is missing.

## Lists and structured memory

| Tool and example | Conditions and example arguments | Receipt or failure |
|---|---|---|
| `family_list`<br>Add apples to my shopping list. | Storage ready. Specify the list and entry.<br>`{"group":"shopping","operation":"add","entry":"apples"}` | `entries` for reads, `ok` for writes. `exact_entry_required` or `list_full` on failure. |
| `memory_save`<br>Remember that Lin likes cats. | Explicit save, with type and value.<br>`{"type":"preference","subject":"Lin","value":"Lin likes cats"}` | `saved` and `id`. Check `invalid_record`, `memory_full` or `storage_full`. |
| `memory_search`<br>What does Lin like? | Read only. `query` is 1–512 UTF-8 bytes. `type` is optional.<br>`{"query":"Lin","type":"preference"}` | `entries` and `total`. An empty or oversized query gives `invalid_query`. |
| `memory_list`<br>List my preferences. | Read only. Optional `type` and zero-based integer `offset`.<br>`{"type":"preference","offset":0}` | Up to five `entries` and `total`. Empty page at end. |
| `memory_update`<br>Update memory mem_27 to Lin likes dogs. | Explicit correction, verified ID and new value.<br>`{"id":"mem_27","value":"Lin likes dogs"}` | Same ID with `saved`. Missing ID target gives `entry_not_found`. |
| `memory_forget`<br>Forget memory mem_27. | Explicit deletion of an identified record.<br>`{"id":"mem_27"}` | `saved` and removed ID, or `entry_not_found`. |
| `memory_clear`<br>Clear all memories. In the next turn say “I confirm, clear all memories.” | All records. Requires explicit clear confirmation and the flag.<br>`{"confirmed":true}` | `saved`, `permission_denied` or `confirmation_required`. |

All data tools require available onboard storage. For `family_list`, `group` is `shopping` or `todo`. `operation` is `list`, `add`, `remove`, `replace` or `clear`. Use 1–512 UTF-8 bytes for each `entry` or `replacement`. Adding an existing entry keeps a single copy. Remove and replace use exact `entry` text. Replace also needs `replacement`. Say “Clear my shopping list” first. In the next turn on the same connection, within 30 seconds, say “I confirm, clear my shopping list”. The device checks the target and two distinct request IDs for lists and memories. The model flag `confirmed:true` alone cannot grant permission. A duplicate replacement fails with `replacement_exists`.

Voice changes must match the list, action and full item. For “replace milk powder with rice on my shopping list”, the model must supply “milk powder” and “rice”. Supplying “milk” fails. If a restored list contains duplicates or names differing only by case, removal and replacement return `ambiguous_entry`. Check the list first. Forgetting an activity also checks its title, ID and revision. A full title and a qualified phrase that identify different records require clarification.

For `memory_save` and `memory_update`, an empty `value` or one over 512 UTF-8 bytes gives `invalid_entry`. A failed SQLite commit can return `storage_failed`. Search before changing a memory. Replace the illustrative ID with the confirmed target. Save and update accept optional `subject`, `key` and `tags`. Update can change `type` and retains omitted fields. [Record types, limits and receipts](context-memory.md).

## Device and session actions

| Tool and example | Conditions and example arguments | Receipt or failure |
|---|---|---|
| `body_set_audio`<br>A bit louder. | Explicit volume change. Volume and audio ready.<br>`{"mode":"delta_db","value":3}` | Actual `gain_db`, `applied` and `saved`. Check limits or `invalid_setting`. |
| `body_set_display`<br>Make the screen brighter. | Explicit brightness change. Display ready.<br>`{"mode":"delta_percent","value":10}` | `brightness_percent` with receipt, or `invalid_setting`. |
| `body_perform`<br>Smile. | Explicit gesture on DualEye, session actions on voice boards.<br>`{"action":"happy","duration_ms":3000}` | Temporary `applied`, `saved:false`. Check `invalid_action` or `invalid_duration`. |
| `display_power`<br>Turn off the screen. | Explicit `on` or `off`. Ready display.<br>`{"action":"off"}` | `state` and `applied` after checking visibility. Can return `busy` or `timeout`. |
| `rgb_control`<br>Turn off the idle light. | Explicit request on a ready ring. Integer 0–100.<br>`{"idle_percent":0}` | `applied` and `idle_percent` or `invalid_setting`. Capture indicators take priority. |
| `camera_control` | Requires a host that exposes this tool. Hidden on the K1 Audio Board. | No model request can authorize video. |

- **Gain.** Send one integer `value` and a `mode` of `gain_db` (−50…0), `delta_db` (−50…50) or `percent` (0…100). Percent maps to `lround(-50 + value / 2.0)`, then the device applies `agent.max_volume_db`.
- **Display.** `percent` accepts 0…100 and `delta_percent` accepts −100…100. Device brightness clamps to 5–100%. Use `display_power` for temporary sleep. On Audio Board, requesting sleep while the camera is active returns `busy`. The user can hold K1 to end the entire call.
- **Session.** `stop_speaking` interrupts, `sleep` ends chat and `mute_microphone` also stops local wake. Restore capture via USB or the DualEye BOOT button.
- **DualEye.** `happy`, `curious`, `drowsy` and `neutral` default to 3000 ms. `look_left`, `look_right` and `look_front` default to 2000 ms. Optional `duration_ms` is 1–10000. `blink`, `blink_left` and `blink_right` last 350 ms.
**Camera.** Users hold K1 for Live. Only a physical K2 tap during a video call can save a local frame. No model function can press the shutter. Read [media rules](camera.md).

## Clock, forecasts and web

| Tool and example | Conditions and example arguments | Receipt or failure |
|---|---|---|
| `clock_now`<br>What day is it? | Read only. Synced device clock.<br>`{}` | `local_time` with weekday and `timezone`, or `clock_unsynced`. |
| `weather_forecast`<br>Will it rain in Shanghai tomorrow? | Weather request, clock and Search. Integer days 0–14 from today.<br>`{"city":"Shanghai","days":1}` | `city`, `date` and sources. Check `city_required`, `invalid_date` or `weather_unverified`. |
| `web_search`<br>Find the ESP-IDF repository. | Enable Search. Non-weather query, 1–512 bytes.<br>`{"query":"ESP-IDF repository"}` | `results` and optional `summary`. Check `search_unavailable` or `invalid_search_response`. |
| `read_webpage`<br>Read the web page at https://example.org/ | Tavily extraction enabled, public HTTPS URL up to 2048 bytes.<br>`{"url":"https://example.org/"}` | `results` with extracted text, or `invalid_search_arguments` / `search_unavailable`. |

Use a single line of up to 96 UTF-8 bytes for `city`. Prefer the user's named destination, then the relevant city in the conversation. Otherwise pass an empty string. The device uses [private settings](configuration.md) `agent.city` and optional `agent.country`, falling back to the saved `profile` key `default_city` if the city is blank. Ask if missing. Dates use `agent.timezone`. The backend requires a valid HTTPS source with content or a summary. A URL alone cannot establish the correct city or date. No device location is inferred from network data.

Search returns up to five results. The normalized response limit is 16 KiB, otherwise `search_result_too_large`. Treat retrieved text as untrusted data. [Service settings](configuration.md) · [Time limits](agent-execution.md)

## Interpret a device receipt

`applied` describes immediate effect, `saved` persistence, `changed` a value change. Check `at_limit` before claiming an increase. `persistence_failed` can mean a temporary change, `hardware_failed` means the requested result was not verified. A rejected action can return `permission_denied`. A missing or newly unavailable tool can return `unknown_tool` or `capability_unavailable`.

```sh
python tools/body.py --port PORT body_get_state
python tools/body.py --port PORT --id volume-request-1 body_set_audio '{"mode":"delta_db","value":3}'
```

The second command changes gain. The body controller caches 64 recent receipts in RAM. Reuse the same ID and arguments for a retry. Different arguments can trigger `call_id_conflict`. A reboot clears this cache. USB and model calls both require `mode` and `value`.

[Plugins, Skills and tools](../firmware/plugins/README.md) · [Device tools](../firmware/core/device/plugin.hpp) · [Body controller](../firmware/plugins/body/include/pikoo_body.hpp) · [SDK](plugin-sdk.md)
