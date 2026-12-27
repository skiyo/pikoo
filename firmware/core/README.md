# Agent Core on ESP32-S3

**English** | [简体中文](README.zh-CN.md) · [Documentation](../../docs/README.md)

**Agent Core** is the C++ runtime on every Pikoo board. [ESP32-S3 Core](../../docs/local-agent.md) is the smallest board profile. It lets you test the same storage and USB paths without a microphone, camera or display.

The [scene sampler](include/pikoo_scene_sampler.hpp), [audio inbox](include/pikoo_pcmu_inbox.hpp) and [usage tracker](include/pikoo_live_usage.hpp) are portable C++ policies. The ESP32 transport owns their state. Host tests exercise these policies without credentials or a camera. Only the [Audio Board video profile](../../docs/parallel-vision.md) activates the WebRTC path.

## What Core does with a request

Imagine a child asking “Will it rain tomorrow?” during a conversation about Shanghai.

1. [Live](pikoo_agent.cpp) handles voice events. The session delegates a task to the [backend](pikoo_backend.cpp). A USB `agent ask` request can start a text task directly.
2. [Context selection](memory/context.inc) can supply a recent city. The forecast tool falls back to private settings, then a saved city. If the city is missing, ask for it. Stored text and earlier answers grant no permission to act.
3. The [runtime](include/pikoo_runtime.hpp) supplies current capabilities and Skills. The [policy](include/pikoo_policy.hpp) filters the functions the reasoning service can propose. The agent checks the specific arguments and availability again before execution.
4. The [forecast executor](search/tools.inc) uses the synchronized date and the named city. The backend checks sources and returns a result or a failure. An interruption cancels pending work. Completed changes stay in place.

Speech and reasoning run through configured providers. The device owns the session, task order, permission checks, hardware calls and local store. [Execution timeline](../../docs/agent-execution.md) · [Privacy](../../SECURITY.md)

## Four core services

| Module | Responsibility | Check before use |
|---|---|---|
| [Device](device/plugin.hpp) · [Skill](device/SKILL.md) | `device_capabilities` lists actions and dependencies. `device_status` reads current state. | Use [USB](../../docs/firmware.md) to compare capabilities and state. |
| [Memory](memory/tools.inc) · [Skill](memory/SKILL.md) | Six `memory_*` functions plus `family_list`. [Structured records and lists](../../docs/context-memory.md) use onboard SQLite. | Storage must be writable for changes. Clearing requires explicit confirmation. |
| [Clock](clock/tools.inc) · [Skill](clock/SKILL.md) | `clock_now` gives local date, weekday and time. | Check synchronization and time zone. |
| [Search](search/tools.inc) · [Skill](search/SKILL.md) | `web_search`, `weather_forecast` and optional `read_webpage`. | Check Wi-Fi, service credentials, city and date for weather, and a compatible extraction endpoint for pages. |

## Where hardware joins Core

The [generated catalog](../../tools/plugin_catalog.py) binds 13 service tools and 7 hardware tools across all profiles. The [plugin registry](pikoo_plugin.cpp) reads probes and tracks asynchronous work. A board may expose fewer tools. Compare [Volume and Camera](../../examples/README.md) with the [hardware catalog](../plugins/README.md) before [adding a capability](../../docs/plugin-sdk.md).

## Live camera boundaries

The [Audio Board transport](../../docs/parallel-vision.md) accepts permitted preview samples. Live can answer a visual question in the same call. The device does not issue a standalone image request, archive the raster or generate per-frame memories. Shared vision helpers support host compatibility tests. Preserve existing SQLite photo links and signed album access.

## Follow a result to storage

[Recall and maintenance](memory/recall.inc) select records and build replies. [SQLite](pikoo_store.cpp) owns the schema and transactions. The [Flash worker](../platform/esp32/main/flash_memory.cpp) serializes operations. Check the activity revision before accepting a late summary and check the commit receipt before reporting success. [Completed works](../../docs/files.md) have a separate SD queue and confirmation rules. A file failure leaves the memory path available.
