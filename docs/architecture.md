# Agent architecture

**English** | [简体中文](architecture.zh-CN.md)

All board profiles run the same C++ Agent. Its built-in service interfaces are OpenAI Live, LLM and Responses web search. Wi-Fi provides connectivity as a hardware extension. Audio I/O and adjustable speaker gain are separate hardware capabilities. The ESP32 owns sessions, memory, search orchestration and local mutations. Configured services provide model inference and search results. USB is an independent entry point for local memory and configured reasoning. Voice is another way to reach the same Agent.

```mermaid
flowchart LR
    Extension[Board drivers and controls] <--> ESP[ESP integration]
    USB[USB text and diagnostics] <--> ESP
    ESP <--> Core[Shared C++ Agent]
    Core <--> Voice[Live adapter]
    Core <--> Backend[Reasoning and search adapters]
    Backend <--> Worker[Bounded HTTPS worker]
    Core <--> Store[(Device storage)]
```

## Modules and responsibilities

| Module | Responsibility | Boundary |
|---|---|---|
| `pikoo_config` | Parse and validate AgentConfig and full endpoints | Reject unsupported protocols before connecting |
| `LiveAgent` | Voice events, delegation and classified context | Provider messages cannot directly mutate NVS |
| `Body` | Body argument validation, receipts and temporary action scheduling | Shared by Agent, USB and buttons; separate from driver execution |
| `BackendAgent` | Reasoning rounds and tool orchestration | Bounded deadline, rounds and result sizes |
| Provider adapters | Responses, Chat Completions, search normalization | Protocol selection is explicit |
| `HttpResponse` | Incremental bounded HTTP parsing | Handles network fragments independently of JSON meaning |
| ESP network worker | Verified TLS and request execution | Returns tagged results; does not own family state |
| Storage | Configuration and two-slot family snapshots | Different partitions and export rules |
| Board profile and extensions | Select drivers, default flags and controls | The tool registry checks runtime availability before advertising and invoking body tools |

Board defaults and build switches live in `firmware/boards/profiles.cmake`. ESP integration loads runtime switches from NVS. Tool availability depends on the selected profile, the saved switches and driver initialization. All profiles retain search and memory. When search is disabled, the core returns `search_unavailable`. See [board profiles](hardware-profiles.md).

The Agent implementation lives in `firmware/core`. Hardware is grouped by capability under `firmware/plugins`, with board wiring and selection in `firmware/boards`. The public C++ plugin SDK lives in `sdk/plugin`. ESP32 startup and service transport live in `firmware/platform/esp32`. Native tests exercise the same core. Desktop execution does not reproduce ESP scheduling, heap fragmentation or radio behavior.

## A delegated turn

1. Local wake transitions to a voice connection; readiness enables audio upload.
2. Live emits classified transcripts and a client delegation request.
3. The Agent creates a backend task from bounded context, using the delegation identity.
4. The configured LLM can answer or request a registered tool. The ESP validates arguments and executes local mutations; search is delegated to the selected search adapter.
5. Tool results return to the LLM within the task's budget. Each applied body step also sends immediate verified progress while the task continues remaining actions.
6. The completed result returns to Live under the same delegation ID for speech. Errors remain errors; a failed write is not reported as success.

A successful persisted write is not rolled back when subsequent speech fails. Call-ID receipts protect retried events within the retained window. The architecture does not promise global semantic deduplication.

Body routing accumulates transcript fragments, handles coalesced/out-of-order decisions and retains negation/quotation tails as context. Body delegation waits for a 2.5-second quiet window before foreground reasoning validates the full intent. Keywords never drive hardware directly; no background model is added.

## Scheduling and cancellation

Realtime audio tasks do not wait synchronously for backend HTTP. At most one backend HTTP request runs at once. Each task permits four model rounds and 30 seconds overall; search has an eight-second deadline. Responses are bounded to 64 KiB and normalized search results to 16 KiB.

Only the session task changes family state. Worker results carry request tokens; cancellation invalidates the token before late data is handled. Playback epochs prevent old queued samples from being replayed after interruption. Farewell cancels backend work while allowing goodbye playback to drain.

## Transport and memory

All service connections verify TLS certificates. Direct networking is the default. Optional HTTPS CONNECT adds a separately authenticated outer connection; service TLS remains end-to-end. Redirects are not followed. Within one delegation, a fully consumed HTTP connection may be reused only for the same origin and proxy settings. Cancellation, incomplete responses, `Connection: close`, a new task or 15 seconds idle discard it. A transport failure before a complete inference response permits one same-request retry within the original deadline. Cancellation, HTTP errors and expiry are not retried; tools execute only after a complete response.

cJSON allocations prefer PSRAM on ESP32-S3, reserving internal memory for Wi-Fi, TLS and DMA. PCM16 mono supports 16/24 kHz with a 900 ms prebuffer and bounded PSRAM queue. USB status exposes internal-heap low water, largest free block, backend stack headroom and queue peaks. These are board metrics, distinct from host RSS.

## Storage boundaries

`agent_secret` contains replaceable ordinary-NVS service settings. `agent_data` uses two snapshot slots for lists, memories, bounded context and receipts. Volume, brightness and mounting orientation are separate device settings; temporary expressions and gaze do not write Flash. See [context and memory](context-memory.md) for limits and [security](../SECURITY.md) for physical-access and provider boundaries.

[Lifecycle](conversation-lifecycle.md) · [Tools](family-tools.md) · [Development](development.md)
