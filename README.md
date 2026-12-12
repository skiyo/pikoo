# Pikoo · Hardware AI Agent 3.0

**English** | [简体中文](README.zh-CN.md)

Pikoo runs on an ESP32-S3. It knows which hardware is available, keeps shared memories on the board and checks the result of each action. Connect your choice of compatible services for speech, reasoning and search.

**[Set up a board](docs/getting-started.md)** · [Use Pikoo](docs/usage.md) · [Upgrade an existing device](docs/migration.md) · [All guides](docs/README.md)

![Concept for the DualEye enclosure](docs/images/pikoo-enclosure.webp)

## What Pikoo can do

| Try saying | What to look for |
|---|---|
| “Remember that my default city is Shanghai.” Then “Will it rain tomorrow?” | [Explicit memory](docs/context-memory.md) supplies the city. The forecast needs a synced clock, Search and a source for that day. |
| “Read this page.” | On Audio Board, [review the photo](docs/camera.md) on the rear screen. Send it with K1 or the on-screen check mark. |
| “Look up the ESP-IDF repository and give me the source.” | Check the link returned by the [search service](docs/configuration.md). |
| “A bit louder, then turn off the screen.” | Check the actual gain and screen separately. If the second step fails, the first change stays applied. |
| “Don't open the camera.” | A negative request grants no permission to open it. |

## How it works

```mermaid
flowchart TD
    U["Voice"] --> L["Live · speech and delegation"]
    L <--> A["Agent · sessions and tasks"]
    D["USB and buttons"] --> A
    A <--> C["Capability registry and Skills"]
    A <--> M["Onboard memory"]
    A --> R["LLM · proposes calls"]
    R --> P["TurnPolicy · latest request"]
    P --> T["Tool registry · check and dispatch"]
    T --> H["Hardware plugins"]
    T --> S["Clock, weather and web"]
    T --> M
    H --> E["Results and errors"]
    S --> E
    M --> E
    E --> A
```

Live gets a capability summary when it connects. Each reasoning round uses current tools and Skills. The device checks the latest user request and hardware readiness before execution. Direct USB memory commands work offline. [Follow a request](docs/agent-execution.md) · [Permissions](docs/capabilities.md)

## Supported hardware

| Board | Choose it for | First check |
|---|---|---|
| [Audio Board v1.1](docs/audio-board.md) | Voice and vision with the SKU 30499 rear display, OV5640, touch and RGB ring | K2 for conversation, hold K1 for local preview |
| [DualEye 1.28](docs/dualeye.md) | Voice, animated eyes and gaze on two round displays | BOOT or “Hi, Pikoo” |
| [ESP32-S3 Core](docs/hardware-profiles.md) | USB development and local memory without peripherals | USB readback. Build with `--wifi` for network tasks. |

## Quick start

1. [Identify the board and install](docs/getting-started.md) using a verified backup and a matching build and installer. The [main CI builds](https://github.com/skiyo/pikoo/actions/workflows/checks.yml?query=branch%3Amain) are bench artifacts. Match the installer to the manifest’s `source_commit`. After installation, run `status` and check for `agent_version` 3.
2. [Save a temporary memory](docs/usage.md#try-the-local-tools), reboot, read it and remove it by ID. No provider key is needed.
3. [Configure services](docs/configuration.md). For English speech use `en`, for Chinese use `zh-CN`. The wake phrase stays “Hi, Pikoo”.

## Build your own Pikoo

[Map a board in JSON](docs/hardware-profiles.md) · [Add a driver or service](docs/development.md) · [Implement a plugin](docs/plugin-sdk.md) · [Tool reference](docs/family-tools.md) · [Contribute](CONTRIBUTING.md)

Agent 3.0 identifies the device architecture. The default firmware version is `2.0.0`, the plugin SDK is v1 and family snapshots use v2. [Build and verification records](docs/release.md)

## Privacy & licensing

Standby wake audio stays local. Active requests can send speech, relevant memory or search terms to configured services. A photo requires confirmation on the device. [Data flow and security](SECURITY.md)

Original code, docs and artwork use [Apache-2.0](LICENSE). Wake weights and firmware containing them carry [separate non-commercial terms](models/hi-pikoo/LICENSE.md). [Model files](models/hi-pikoo/README.md) · [Third-party notices](THIRD_PARTY.md) · [NOTICE](NOTICE)
