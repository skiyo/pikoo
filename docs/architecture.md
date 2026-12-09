# Agent architecture

**English** | [简体中文](architecture.zh-CN.md)

Pikoo runs one shared C++ Agent on ESP32-S3. A board profile describes how its peripherals connect. Hardware plugins provide those capabilities to the same Agent. The minimal firmware can verify local memory over USB. Voice and online tasks use the relevant plugins and configured services.

```mermaid
flowchart TB
    Board["Board profile · pins, peripherals and defaults"] --> Plugins["Hardware plugins · audio, eyes, Wi-Fi"]
    Plugins <--> Platform["ESP32 platform · ESP-IDF and I/O"]
    USB["USB console"] <--> Platform
    Platform <--> Agent["Shared Agent · sessions, memory and tools"]
    Platform <--> Flash["Onboard Flash · NVS"]
    Agent <-->|"Platform transport over Wi-Fi"| Services["External services · Live, LLM and Search"]
    SDK["Public C++ plugin SDK"] -.-> Plugins
    SDK -.-> Agent
```

## Modules and responsibilities

| Layer | Location | Responsibility |
|---|---|---|
| ESP32-S3 platform | `firmware/platform/esp32/` | ESP-IDF startup and tasks, USB, network transport, onboard storage and shared I²C |
| Agent core | `firmware/core/` | Sessions, recent context, persistent memory, tool dispatch and the Live, LLM and Search protocol interfaces |
| Hardware plugins | `firmware/plugins/` | Audio, volume, eyes, single display, Wi-Fi, wake, button, touch, RGB and microSD |
| Hardware profiles | `firmware/boards/` | JSON for chip instances, pins, roles and defaults |
| Public plugin SDK | `sdk/plugin/` | C++ plugin descriptors, tool registration and invocation contracts. The core implements registration. |

Reuse a profile for the same wiring and peripherals. Change the profile for pin assignments or defaults. Add driver support in the relevant plugin when a peripheral controller changes, then assemble it in the profile. On Audio Board v1.1 an I²C expander reads K2. DualEye uses BOOT, local wake and two round displays. Both call the same Agent. See [Board profiles](hardware-profiles.md) and the [Plugin SDK](plugin-sdk.md).

The `camera_companion` preset owns ringback, the local greeting, microphone gating and standby. The `companion` preset keeps the established two-eye interaction. The shutter role can be wired through the TCA9555 or direct GPIO. The host simulator uses the same profile resolver and wearable state machine.

## A delegated turn

### Offline memory over USB

1. Enter muted standby and send an `agent memory` operation to add a disposable, explicitly named item.
2. The Agent validates the operation and commits it to the onboard `agent_data` partition. The minimal profile supports this path.
3. Reboot, list memory over USB to verify the item and remove it. Follow the [User guide](usage.md#try-the-local-tools) for commands.

### Adjust speaker volume through voice

1. A button or local wake starts the session. Once Live is ready, the Agent uses transcripts and client delegation to start a backend task.
2. The LLM receives available tool definitions and the volume Skill. On “a bit louder,” it can call `body_set_audio` with `{"mode":"delta_db","value":3}`.
3. The Agent rechecks that the volume plugin is ready before dispatch. The device executor validates the arguments and call ID, then applies the gain through the driver.
4. The driver reports actual gain, application and persistence. The Agent sends confirmed progress and the final result to Live under the same delegation ID. Hardware and save failures have separate receipts.

Committed changes survive later voice failures. Call-ID receipts suppress repeat execution within their retention window. Body routing combines transcript fragments and retains negation and quotation tails. A body delegation waits for 2.5 seconds of quiet before the foreground task interprets the full request.

## Scheduling and cancellation

Realtime audio tasks do not wait synchronously for backend HTTP. At most one backend HTTP request runs at once. Each task permits four model rounds and 30 seconds overall; search has an eight-second deadline. Responses are bounded to 64 KiB and normalized search results to 16 KiB.

Only the session task changes family state. Worker results carry request tokens; cancellation invalidates the token before late data is handled. Playback epochs prevent old queued samples from being replayed after interruption. Farewell cancels backend work while allowing goodbye playback to drain.

## Transport and memory

All service connections verify TLS certificates. Direct networking is the default. Optional HTTPS CONNECT adds a separately authenticated outer connection; service TLS remains end-to-end. Redirects are not followed. Within one delegation, a fully consumed HTTP connection may be reused only for the same origin and proxy settings. Cancellation, incomplete responses, `Connection: close`, a new task or 15 seconds idle discard it. A transport failure before a complete inference response permits one same-request retry within the original deadline. Cancellation, HTTP errors and expiry are not retried; tools execute only after a complete response.

cJSON allocations prefer PSRAM on ESP32-S3, reserving internal memory for Wi-Fi, TLS and DMA. PCM16 mono supports 16/24 kHz with a 900 ms prebuffer and bounded PSRAM queue. USB status exposes internal-heap low water, largest free block, backend stack headroom and queue peaks. These are board metrics, distinct from host RSS.

## Storage boundaries

`agent_secret` contains replaceable ordinary-NVS service settings. `agent_data` uses two snapshot slots for lists, memories, bounded context and receipts. Volume, brightness and mounting orientation are separate device settings; temporary expressions and gaze do not write Flash. See [context and memory](context-memory.md) for limits and [security](../SECURITY.md) for physical-access and provider boundaries.

[Lifecycle](conversation-lifecycle.md) · [Tools](family-tools.md) · [Development](development.md)
