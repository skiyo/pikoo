# Agent Core on ESP32-S3

**English** | [简体中文](README.zh-CN.md) · [Documentation](../../docs/README.md)

**Agent Core** is the C++ runtime on every Pikoo board. [ESP32-S3 Core](../../docs/local-agent.md) is the smallest board profile. It lets you test the same storage and USB paths without a microphone, camera or display.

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

## Follow an observation into Live

A photo request has its own identity and deadline. [`vision_request`](pikoo_backend.cpp) prepares a Responses request. The platform streams the [JPEG body](include/pikoo_vision.hpp) on a dedicated transport. `decode_vision` validates the structured observation in a completed response.

After the controller checks the image, [LiveAgent](pikoo_agent.cpp) sends a brief answer followed by silent details. Each piece fits in 500 bytes including escaping and instructions, and has its own receipt. A signed file reference and photo identifier link a saved observation. Changing the image retires pending receipts. [Platform handoff and failure cases](../../docs/parallel-vision.md)

## Follow a result to storage

[Recall and maintenance](memory/recall.inc) select records and build replies. [SQLite](pikoo_store.cpp) owns the schema and transactions. The [Flash worker](../platform/esp32/main/flash_memory.cpp) serializes operations. Check the activity revision before accepting a late summary and check the commit receipt before reporting success. [Completed works](../../docs/files.md) have a separate SD queue and confirmation rules. A file failure leaves the memory path available.
