# Pikoo

**A real-time AI agent for children, built on ESP32-S3 hardware.**

Say “Hi, Pikoo” and ask why the Moon changes shape. With a camera, Pikoo can read a word on a card. With two round displays, it can wink back. Each **hardware plugin** comes with a **Skill** that tells the agent when to use it and how to interpret the result.

[Get started](docs/getting-started.md) · [Explore plugins](firmware/plugins/README.md) · [Run an example](examples/README.md) · [Documentation](docs/README.md) · [简体中文](README.zh-CN.md)

## What Pikoo can do

| Try saying | What happens | What you need |
|---|---|---|
| “Why does the Moon change shape?” Then “Can you explain it with a ball?” | Pikoo follows the topic across turns. [Interrupt](docs/conversation-lifecycle.md) a long answer and ask for a shorter one. | Either voice board + Live |
| “Read this word.” After the answer, “What does it mean?” | Review the [photo](docs/camera.md) and press K1 or tap the check mark to send it. Ask about the word once Pikoo reads it. | Audio Board + camera, rear display and vision model |
| “Remember that Lin likes planets.” Later, “What does Lin like?” | The [shared preference](docs/context-memory.md) survives a restart. Use a name because Pikoo cannot identify speakers. | Writable storage |
| “Add cardboard to my shopping list.” Then “What's on my list?” | Pikoo [reads the list back](docs/usage.md) before a craft project. Ask to remove the exact item when finished. | Writable storage |
| “Will it rain in Shanghai tomorrow?” | Pikoo checks the local date and looks up a forecast for the city. Review the source before planning a walk. | Synced clock + Search |
| “How many moons does Mars have? Find a NASA source.” | Pikoo [searches the web](docs/usage.md#time-weather-and-search) and returns links you can check together. | Search |
| “Blink your left eye.” Then “Look right.” | The [animated eyes](docs/dualeye.md) blink and turn. Left and right are from the viewer's perspective. | DualEye |
| “A bit louder, then turn off the screen.” | Pikoo raises the volume within its limit and checks the screen separately. A failed second step leaves the first change in place. | Volume + display |
| “Don't open the camera.” | The [permission check](docs/capabilities.md) blocks an open action. A photo upload also requires physical confirmation. | Audio Board |

For spoken tasks, set up Wi-Fi and a compatible live voice service. Tasks that call tools also use a reasoning model. Adults choose the [services](docs/configuration.md) and can try [local USB memory](docs/usage.md#try-the-local-tools) before connecting any of them.

## Hardware plugins and Skills

A **plugin** connects a device capability to the agent. Its **Skill** is a short set of instructions for the model. A **tool** is a function the agent can call. Several plugins share a tool, and some only report state.

| Plugin | What it adds |
|---|---|
| [`audio`](firmware/plugins/audio/) | Microphone input and speaker playback for live conversation. |
| [`wake`](firmware/plugins/wake/) | On-device detection of “Hi, Pikoo” in unmuted standby. |
| [`volume`](firmware/plugins/volume/) | Adjust speaker gain within a configured ceiling and report whether the setting was saved. |
| [`button`](firmware/plugins/button/) | Map BOOT or K1/K2 to physical actions for the selected board. |
| [`session`](firmware/plugins/interaction/) | Stop speaking, end a conversation or mute the microphone. |
| [`display`](firmware/plugins/display/) | Set brightness from 5% to 100% or temporarily switch the screen off. |
| [`eyes`](firmware/plugins/eyes/) | Draw blinks, gaze and expressions on two round screens. |
| [`camera`](firmware/plugins/camera/) | Open a local viewfinder, capture a still and wait for review before sharing. |
| [`touch`](firmware/plugins/touch/) | Handle local screen input, including photo confirmation. |
| [`rgb`](firmware/plugins/rgb/) | Adjust idle lighting while active microphone and camera indicators take priority. |
| [`sd`](firmware/plugins/sd/) | [Shared activities and local files](docs/storage.md). Opt in to keep reviewed photos and documents. Memory works without the card. |
| [`wifi`](firmware/plugins/wifi/) | Connect to configured services and report network state. |
| [`body`](firmware/plugins/body/) | Read current settings and route supported gestures and session actions. |

[Browse every manifest, Skill and implementation](firmware/plugins/README.md) · [Build a plugin](docs/plugin-sdk.md)

## What runs in Agent Core

[Agent Core](firmware/core/README.md) runs on every board. It manages conversations, selects the Skills and tools available for each turn, checks the latest request and executes calls in order. It can cancel pending work and report which steps actually took effect.

```mermaid
flowchart TD
    V["Speech"] --> L["Live voice service"]
    L <--> A["Agent Core on ESP32-S3"]
    U["USB or physical controls"] --> A
    C["Available plugins and Skills"] --> A
    A --> R["Reasoning service proposes tools"]
    R --> P["Check intent, arguments and readiness"]
    P --> T["Run authorized calls in order"]
    T --> H["Hardware plugins"]
    T --> S["Core services"]
    H --> E["Result or error"]
    S --> E
    E --> A
```

| Core service | What it does |
|---|---|
| [`device`](firmware/core/device/) | Discover capabilities and read live state, such as whether the microphone is active. |
| [`memory`](firmware/core/memory/) | Save, find, correct and delete shared records. Manage shopping and to-do lists. |
| [`clock`](firmware/core/clock/) | Read synchronized local time and resolve dates such as “tomorrow”. |
| [`search`](firmware/core/search/) | Search the web, check forecasts and read public pages when extraction is configured. |

There are [20 tools](docs/family-tools.md) across the full catalog. The model sees a smaller selection when hardware, configuration or permission is missing. [Follow one request](docs/agent-execution.md)

## Hi Pikoo wake model

The two voice boards listen locally for **“Hi, Pikoo”** in unmuted standby. Say it as one phrase. The detector accepts “Piku” and “Piko”. It signals a wake event. Live handles speech once connected.

| Detector | Details |
|---|---|
| Model | [Streaming INT8 TFLite](models/hi-pikoo/README.md) · 516,016 bytes · 16 kHz mono |
| Decision | Run inference every 30 ms. Trigger when the mean of the last three scores reaches `679/768`. |
| Evidence | On a reused host test set, all 60 synthetic targets triggered and 2 of 300 negatives triggered. Both false positives sounded similar to the wake phrase. |

**Child speech validation is still pending.** Pauses, timing and similar words affect detection. [Model card](models/hi-pikoo/MODEL_CARD.md) · [Training and evaluation](training/README.md)

## Experimental boards

All three profiles target ESP32-S3 with 16 MiB flash, 8 MiB octal PSRAM and native USB. Choose a starting point by the interaction you want.

| Board | Best first experiment | Profile |
|---|---|---|
| [Waveshare Audio Board v1.1](docs/audio-board.md) | Chat with K2. Hold K1 for a local preview with the OV5640 camera and SKU 30499 rear touch display. | [`waveshare-audio-v1.1`](firmware/boards/waveshare-audio-v1.1.json) |
| [Waveshare DualEye 1.28](docs/dualeye.md) | Start a voice session with BOOT and ask the two round screens to blink. Use the non-touch board. | [`waveshare-dualeye-1.28`](firmware/boards/waveshare-dualeye-1.28.json) |
| [ESP32-S3 Core](docs/local-agent.md) | Use USB to save a memory and read it after reboot. Add `--wifi` for online text tasks. | [`esp32s3-core`](firmware/boards/esp32s3-core.json) |

## Try it yourself

**Without a board**, prepare [C++17 and cJSON](examples/README.md) and run the two bundled examples from the repository root. They simulate a speaker and a viewfinder without service keys.

```sh
bash tools/test-local-agent.sh --examples
```

**With a board**, [check the wiring](docs/hardware.md), [build and install](docs/getting-started.md) with ESP-IDF 5.5.5, then [test memory over USB](docs/usage.md#try-the-local-tools). Configure online services when ready. To use your own hardware, start with a [board profile](docs/hardware-profiles.md) and the [plugin SDK](sdk/plugin/README.md).

## Open source and privacy

Pikoo is a development project for adults to build and explore with children. Standby wake audio stays on the device. Active conversations can send speech, relevant memories and search terms to the providers you choose. Review photos together before sending. [Data flow and privacy](SECURITY.md)

- **Source** · Original code is [Apache-2.0](LICENSE). [Third-party notices](THIRD_PARTY.md) apply to other components.
- **Weights** · The [Hi Pikoo weights](models/hi-pikoo/LICENSE.md) are available for non-commercial use. The repository includes [training and evaluation code](training/README.md). Recordings and a matching training checkpoint are not included.
- **Builds** · Agent 3.0 uses [`3.0.0-dev`](VERSION) firmware for new installations. CI checks all three boards and publishes only the model-free Core package. [Build and verification](docs/release.md) · [Contribute](CONTRIBUTING.md)
