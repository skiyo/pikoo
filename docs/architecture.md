# How the ESP32-S3 hardware agent works

**English** | [简体中文](architecture.zh-CN.md) · [Documentation](README.md)

The same [Agent Core](../firmware/core/README.md) runs the three experimental boards. A child can ask for a wink on DualEye or read a card with Audio Board. The difference starts with a board profile, then a [hardware plugin and its Skill](../firmware/plugins/README.md). Live and the reasoning model run at configured endpoints. The board owns permission checks and hardware execution. [System overview](../README.md) · [Trace a task](agent-execution.md)

## One request, three lifetimes

“Write up our paper plane trials.” A turn can produce a spoken reply, a short record of the last confirmed adjustment and a complete report. Each has its own completion condition. The flight log remains a valid project with or without a card.

| Decision | Owner | Evidence |
|---|---|---|
| What may the model see? | [Session and policy](capabilities.md) | Current request, selected context, enabled tools and relevant Skills. Private settings come from [USB configuration](configuration.md). |
| What was actually heard? | [Playback and memory](context-memory.md) | Completed playback in the matching generation. Interrupted or uncertain text can be omitted. |
| What can be reopened? | [File service](files.md) | Complete authored text, local opt-in and a successful card write receipt. |

## From wiring to a callable capability

```mermaid
flowchart TD
    B["Board JSON · pins, buses and roles"] --> G["Profile resolver"]
    G --> D["Chip drivers · ES8311, OV5640, JD9853"]
    G --> I["Interaction preset · BOOT or K1/K2/K3"]
    D <--> P["ESP32 platform · tasks and buses"]
    D --> X["Plugins · volume, camera, display"]
    M["plugin.json and SKILL.md"] --> K["Build-time catalog"]
    G --> K
    K --> X
    X --> C["SDK · probes and Skills"]
    X --> T["Tool executors"]
    C --> A["Agent · capability and tool registries"]
    I <--> A
    A --> T
    T --> X
```

## Modules and responsibilities

Follow a wink through the diagram. The [DualEye profile](../firmware/boards/waveshare-dualeye-1.28.json) selects the eyes view. When the display is ready, the [eyes Skill](../firmware/plugins/eyes/SKILL.md) describes the gesture and [`body_perform`](../firmware/plugins/body/plugin.hpp) offers it. On the single-panel Audio Board, the same tool can control the session but omits eye gestures.

| Layer | Location | Responsibility |
|---|---|---|
| ESP32-S3 platform | `firmware/platform/esp32/` | Boot, tasks, USB, transport, onboard storage and shared buses |
| Agent core | `firmware/core/` | Sessions, context, durable memory, tool dispatch and the Live, LLM and Search interfaces |
| Hardware plugins and drivers | `firmware/plugins/` | Capability interfaces and chip implementations, such as ES7210/ES8311 for `audio` and JD9853 or GC9A01 for `display` |
| Hardware profiles | `firmware/boards/` | JSON for buses, addresses, pins, instances, logical roles and defaults |
| Interaction presets | `firmware/plugins/interaction/` | Input handling and wearable ringback, greeting, microphone and standby timing |
| Public plugin SDK | `sdk/plugin/` | C++ plugin readiness, tool registration, Skills and execution receipts |

Audio Board samples K1 (`conversation`, EXIO9), K2 (`camera`, EXIO10) and K3 (`shutter`, EXIO11) in one TCA9555 port read. The `camera_companion` session task owns transitions. DualEye retains BOOT and its `companion` preset.

The platform requires an ESP32-S3 with 16 MiB flash, 8 MiB octal PSRAM and native USB Serial/JTAG. Add a JSON profile to reuse supported drivers with new wiring. Add a driver first when the controller changes. [Board profiles](hardware-profiles.md) · [Plugin SDK](plugin-sdk.md)

## Runtime ownership

| Layer | Input → responsibility | Source |
|---|---|---|
| Session | Live events and USB requests → task context, interruption and final delivery | [Agent](../firmware/core/pikoo_agent.cpp) |
| Capabilities | Compiled plugins and probes → connection snapshot, permission labels and available Skills | [Plugins and Skills](../firmware/plugins/README.md) · [Registration](../firmware/core/include/pikoo_runtime.hpp) |
| Policy and tools | Latest user text → eligible schemas → argument and availability checks → ordered execution | [Policy](../firmware/core/include/pikoo_policy.hpp) · [Backend](../firmware/core/pikoo_backend.cpp) |
| Memory | The session validates the change and receipt. A storage worker serializes SQLite transactions. | [Policy](../firmware/core/memory/storage.inc) · [Database](../firmware/core/pikoo_store.cpp) · [Mount and queue](../firmware/platform/esp32/main/flash_memory.cpp) |
| Files | The file service accepts authorized work and reviewed photos, assigns IDs and verifies files before use. | [File service](../firmware/core/pikoo_files.cpp) · [Library](../firmware/platform/esp32/main/library.inc) |

## Scheduling and cancellation

Audio processing runs independently of backend HTTP. Each delegation runs one backend HTTP request at a time. Normalized search results are limited to 16 KiB, HTTP responses to 64 KiB. [Execution deadlines](agent-execution.md) distinguish normal tasks, forecasts, hardware actions and confirmed image transfers.

Session owns the active conversation. The SQLite worker applies authorized changes to a private view and returns a receipt to Session. Cancellation invalidates pending tokens and changes the playback generation so old audio cannot reappear. Committed steps survive interruption. [Asynchronous tools](plugin-sdk.md) · [Voice lifecycle](conversation-lifecycle.md)

### What yields when memory is tight

On Audio Board the input task gates local capture and silences playback on K1 hangup. The Live sender disposes of the socket and stops the radio when no client needs it. [Bounded PCM pages](../firmware/core/include/pikoo_playback.hpp) support a 900 ms startup buffer and 10 ms output slices. Audio progress travels as a counter. The decoder checks the complete message limit and processes Base64 in blocks of up to 4 KiB.

The [resource governor](../firmware/core/include/pikoo_resources.hpp) reserves at most two slots across Live setup and active vision, backend and summary requests. An established Live session releases its setup slot. The first reservation needs 24 KiB free internal RAM, a 6 KiB block, 8 KiB DMA-capable memory, a 4 KiB DMA block and 384 KiB PSRAM. With another reservation the thresholds rise to 48, 12, 16, 4 and 768 KiB respectively. The DMA pool overlaps internal RAM. These are initial thresholds for board testing.

During playback, new HTTP work requires at least 250 ms of audio. The microphone queue must be below a quarter full and the most recent Session step within the 20 ms budget. [Network admission](../firmware/platform/esp32/main/network_budget.hpp) releases idle connections under pressure. Summaries yield first. A confirmed photo can wait until its deadline and return to review for fresh confirmation. The vision worker can reuse its own healthy connection within the same scope.

Display health tracks parking, resource waits and transfers separately. Only the display owner can reuse DMA buffers after completion. After a fault it attempts one controlled recovery. If the panel stays isolated, K2 requests a new probe. Confirmation requires a fresh complete render. Active button read retries back off up to 40 ms and a sampling fault requires all keys released.

## Transport and memory

Service connections verify TLS certificates. Direct networking is the default. Optional HTTPS CONNECT authenticates the outer connection independently and keeps the service TLS connection end-to-end. API redirects are disabled.

During a text delegation the worker can reuse a fully consumed HTTP connection for the same origin and proxy settings. Cancellation, an incomplete response, `Connection: close`, a new task or 15 seconds of inactivity discard it. A transport failure before a complete inference response permits one retry within the original deadline. HTTP errors, cancellation and expiry stop the task. Tools run only after a complete response. **Photo uploads have no automatic retry.**

cJSON allocations prefer PSRAM on ESP32-S3, reserving internal memory for Wi-Fi, TLS and DMA. PCM16 mono supports 16/24 kHz with a 900 ms prebuffer and bounded PSRAM queue. USB status exposes internal-heap low water, largest free block, backend stack headroom and queue peaks. These are board metrics, distinct from host RSS.

## Concurrent vision on Audio Board

[Compare both call sequences](parallel-vision.md) · [Data sent to each service](../SECURITY.md) · [Measure camera and voice together](stability.md)

The [photo controller](../firmware/platform/esp32/main/photo_controller.inc) owns the preview, review and answer. Its Wi-Fi request begins at physical confirmation. The voice controller holds a separate request. Either one can release its own request without taking the network away from the other.

- The [vision worker](../firmware/platform/esp32/main/vision_worker.inc) takes one immutable reviewed image at a time. A replacement can wait in a single pending slot while a cancelled transport unwinds. The worker streams Base64 in 1 KiB blocks, owns a separate HTTPS client and closes it after the response. A JPEG is never retried automatically.
- The [reasoning worker](../firmware/platform/esp32/main/backend_worker.inc) can continue a normal task in parallel. Vision pauses background summaries. Under pressure the workers discard idle connections and defer requests. Initial concurrent admission requires 48 KiB free internal RAM, a 12 KiB contiguous block, 768 KiB free PSRAM and the upload queue below one quarter. For vision alone the limits are 24, 6 and 384 KiB and below half the queue. Calibrate these values on hardware, including both TLS layers if a proxy is used.
- The session checks camera session, photo and request IDs before accepting an observation. It waits for a conversational gap or a ready standalone preconnection, then submits one quoted observation. A matching `session.commentary.appended` acknowledges receipt. The first voiced I²S write and playback drain are recorded separately. Live has a continuous audio timeline. During a call the next voiced block after acknowledgment is a timing estimate, not proof of the words spoken.

The Audio Board keeps preview frames, review images, JPEGs, thumbnails and the camera, display, vision and reasoning stacks in PSRAM. The 12 KiB Live WebSocket stack needs contiguous internal RAM. To leave room for it and DMA, the [board defaults](../firmware/sdkconfig.audio.defaults) allow network libraries to place static data in PSRAM and trade two Wi-Fi peak throughput optimizations for internal space. Use a fresh `PIKOO_BUILD_DIR` when upgrading an existing build to avoid reusing an old `sdkconfig`.

In `session trace`, `ws_stack_room` reports the largest internal block in bytes just before task creation. Check `ws_event_error` for event registration errors and `ws_start_error` for startup errors. On the first vision deferral, `vision_ram` records total free internal bytes and `vision_block` records the largest block.

[Controls and consent](camera.md) · [Device acceptance](stability.md)

## Storage boundaries

`agent_secret` holds private settings. `agent_data` supplies the legacy migration. Onboard SQLite stores shared memory, RAM holds short-term context and a separate SD plugin handles files. See [Shared activities and local files](storage.md).

[Lifecycle](conversation-lifecycle.md) · [Tools](family-tools.md) · [Development](development.md)
