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

Audio Board reads K1 (`call`, EXIO9), K2 (`camera`, EXIO10) and K3 (`library`, EXIO11) in one TCA9555 sample.

The platform requires an ESP32-S3 with 16 MiB flash, 8 MiB octal PSRAM and native USB Serial/JTAG. Add a JSON profile to reuse supported drivers with new wiring. Add a driver first when the controller changes. [Board profiles](hardware-profiles.md) · [Plugin SDK](plugin-sdk.md)

## Runtime ownership

| Layer | Input → responsibility | Source |
|---|---|---|
| Session | Live events and USB requests → task context, interruption and final delivery | [Agent](../firmware/core/pikoo_agent.cpp) |
| Capabilities | Compiled plugins and probes → connection snapshot, permission labels and available Skills | [Plugins and Skills](../firmware/plugins/README.md) · [Registration](../firmware/core/include/pikoo_runtime.hpp) |
| Policy and tools | Latest user text → eligible schemas → argument and availability checks → ordered execution | [Policy](../firmware/core/include/pikoo_policy.hpp) · [Backend](../firmware/core/pikoo_backend.cpp) |
| Memory | The session validates the change and receipt. A storage worker serializes SQLite transactions. | [Policy](../firmware/core/memory/storage.inc) · [Database](../firmware/core/pikoo_store.cpp) · [Mount and queue](../firmware/platform/esp32/main/flash_memory.cpp) |
| Files | The SD worker verifies signed photos and works. A K2 tap can save a displayed JPEG. No automatic sampling writes to the card. |

## Scheduling and cancellation

Audio processing runs independently of backend HTTP. Each delegation runs one backend HTTP request at a time. Normalized search results are limited to 16 KiB, HTTP responses to 64 KiB. [Execution deadlines](agent-execution.md) distinguish normal tasks, forecasts, hardware actions and confirmed image transfers.

Session owns the active conversation. The SQLite worker applies authorized changes to a private view and returns a receipt to Session. Cancellation invalidates pending tokens and changes the playback generation so old audio cannot reappear. Committed steps survive interruption. [Asynchronous tools](plugin-sdk.md) · [Voice lifecycle](conversation-lifecycle.md)

### What yields when memory is tight

Audio Board checks K1, K2 and K3 together. A K1 hangup closes capture and stops playback before transport teardown. Button sampling gaps require full release. The display owner waits for DMA completion or isolates the buffer. A display failure revokes the lens without silencing the voice path.

The [resource governor](../firmware/core/include/pikoo_resources.hpp) and [network admission](../firmware/platform/esp32/main/network_budget.hpp) protect audio and DMA capacity. Live setup and expensive HTTP jobs share a limited budget. Automatic summaries yield first. The video encoder is separate from the audio sender. Verify free internal RAM and the largest DMA block on hardware.

## Transport and memory

Service connections verify TLS certificates. Direct networking is the default. Optional HTTPS CONNECT authenticates the outer connection independently and keeps the service TLS connection end-to-end. API redirects are disabled.

During delegation the worker can reuse a fully consumed HTTP connection under the same origin and proxy policy. Never replay a partially sent action. Live video shares the peer with speech.

cJSON allocations prefer PSRAM on ESP32-S3, reserving internal memory for Wi-Fi, TLS and DMA. PCM16 mono supports 16/24 kHz with a 900 ms prebuffer and bounded PSRAM queue. USB status exposes internal-heap low water, largest free block, backend stack headroom and queue peaks. These are board metrics, distinct from host RSS.

## Concurrent vision on Audio Board

[The viewfinder](../firmware/platform/esp32/main/preview_controller.inc) runs during connection. The [lens controller](../firmware/platform/esp32/main/video_lens.inc) grants a fresh generation only after the local display, conversation and mic are ready. The sender admits one sampled H.264 frame at a time. A busy slot or stale generation cannot delay the next audio packet.

K1 closes both media paths. A load-related pause can recover once after five healthy seconds. [Backend HTTP](../firmware/platform/esp32/main/backend_worker.inc) remains available for delegated work. The [K2 shutter](../firmware/plugins/camera/live_snapshot.hpp) pins one read-only JPEG at first contact. Only a qualified release submits it to a dedicated single-producer, single-consumer queue. Three JPEG slots stay available to the preview path. Up to four more hold originals without copying. When writes fall behind, the camera worker can add one 64 KiB slot per frame up to 12 outstanding saves, preserving the Live memory floor and another 256 KiB of working space. It frees extra slots as the queue drains. Each save has its own serial number, card generation and activity reference. A late receipt releases only its own slot. An independent [link receipt](../firmware/core/include/pikoo_photo_links.hpp) can join it to a confirmed activity during idle time.

[Media timing](parallel-vision.md) · [Controls](camera.md) · [Acceptance](stability.md)

## Storage boundaries

`agent_secret` holds private settings. `agent_data` supplies the legacy migration. Onboard SQLite stores shared memory, RAM holds short-term context and a separate SD plugin handles files. See [Shared activities and local files](storage.md).

[Lifecycle](conversation-lifecycle.md) · [Tools](family-tools.md) · [Development](development.md)

## Ownership of the media buffers

[The peer callback](../firmware/platform/esp32/main/rtc_sender.inc) copies validated PCMU and the current opening permission into a fixed [PSRAM queue](../firmware/core/include/pikoo_pcmu_inbox.hpp). Session takes one packet at a time, releases the receive mutex, then decodes and resamples it. A cancelled hello becomes equal-duration silence. Hang-up clears pending audio and interpolation history. The decoder makes no heap allocation per packet.

[The video slot](../firmware/platform/esp32/main/live_frames.inc) transfers ownership between the camera, encoder and sender. The encoder compares reduced pictures. Only the sender can commit a new comparison reference. Each new lens grant invalidates the previous generation. [Timing and usage](usb.md#live-receipts) use bounded numeric snapshots. Acknowledgments and screenshots are independent.
