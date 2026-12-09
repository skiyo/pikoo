# Agent architecture

**English** | [简体中文](architecture.zh-CN.md)

Pikoo shares a C++ Agent and ESP32-S3 platform across profiles. A board JSON selects drivers, wiring, logical roles and the interaction preset at build time. The minimal firmware serves onboard memory over USB.

```mermaid
flowchart TB
    Profile["Board JSON · wiring and extension defaults"]
    Preset["Interaction preset · shutter and session timing"]
    Drivers["Chip drivers · TCA9555 or GPIO"]
    Plugins["Capability plugins · button audio volume"]
    Platform["ESP32-S3 platform · tasks USB buses storage"]
    Agent["Shared Agent · sessions memory tool dispatch"]
    Services["Services · Live LLM Search"]
    SDK["Public plugin SDK · tools and Skills"]
    Profile --> Drivers
    Profile --> Preset
    Drivers <--> Platform
    Drivers <--> Plugins
    Plugins --> Preset
    Preset <--> Agent
    Plugins <--> Agent
    Platform <--> Agent
    Agent <--> Services
    SDK -.-> Plugins
    SDK -.-> Agent
```

## Modules and responsibilities

| Layer | Location | Responsibility |
|---|---|---|
| ESP32-S3 platform | `firmware/platform/esp32/` | Boot, tasks, USB, transport, onboard storage and shared buses |
| Agent core | `firmware/core/` | Sessions, context, durable memory, tool dispatch and the Live, LLM and Search interfaces |
| Hardware plugins and drivers | `firmware/plugins/` | Capability interfaces and chip implementations, such as ES7210/ES8311 for `audio` and JD9853 or GC9A01 for `display` |
| Hardware profiles | `firmware/boards/` | JSON for buses, addresses, pins, instances, logical roles and defaults |
| Interaction presets | `firmware/plugins/interaction/` | Input handling and wearable ringback, greeting, microphone and standby timing |
| Public plugin SDK | `sdk/plugin/` | C++ plugin readiness, tool registration, Skills and execution receipts |

The Audio Board marks its physical shutter key K2. It uses TCA9555 P12 and binds to the `shutter` role. Direct GPIO can serve the same role under `camera_companion`. The `companion` preset keeps the DualEye BOOT and gaze interaction. The hardware profile selects the display controller, native panel layout and `display_view` separately for the supported dual-round and single-panel layouts.

The first platform baseline is ESP32-S3 with 16 MiB flash, 8 MiB octal PSRAM and native USB Serial/JTAG. Add a JSON profile to reuse supported drivers with new wiring. Add a driver first when the controller changes. [Board profiles](hardware-profiles.md) · [Plugin SDK](plugin-sdk.md)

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
