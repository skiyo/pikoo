# 🐱 Hi Pikoo · Hardware AI Agent

**English** | [简体中文](README.zh-CN.md)

Pikoo is an ESP32-S3 hardware Agent. The device owns conversation state, local lists and memory, search, and tool execution. Every profile includes OpenAI-protocol Live, LLM and Search interfaces. Wi-Fi, buttons, audio, volume, display and microSD are hardware extensions.

[Quick start](docs/getting-started.md) · [Board profiles](docs/hardware-profiles.md) · [User guide](docs/usage.md) · [All documentation](docs/README.md)

![DualEye Pikoo enclosure concept](docs/images/pikoo-enclosure.webp)

## Pick a board profile

| Profile | Interaction |
|---|---|
| DualEye 1.28 | Local “Hi, Pikoo” wake, BOOT button and expressive dual eyes |
| Audio Board v1.1 | Hold K2 to start or end Live voice. Standby capture stays off. SKU 30499 LCD, touch diagnostics, RGB status and optional microSD |
| Core only | USB text and local memory on an ESP32-S3 with native USB, 16 MiB Flash and 8 MiB octal PSRAM |

All profiles include persistent memory and search. Search needs a configured provider. Optional body tools depend on the drivers enabled and ready on the device. Set `agent.language` to `zh-CN` for Chinese dialogue. The DualEye wake phrase remains English.

## Install and use

1. Select the profile and verify the physical board. Build this revision with ESP-IDF 5.5.5 or obtain a matching artifact. The [published 2.0.0 Release](https://github.com/skiyo/pikoo/releases/tag/v2.0.0) contains the earlier DualEye package. GitHub Actions produces bench ZIPs for Audio Board and core-only.
2. Back up and verify the board’s full Flash over USB. Use [Quick start](docs/getting-started.md) for the board-checked dry run and installation.
3. Configure 2.4 GHz Wi-Fi and reasoning. Add Live for voice and a search provider for web results. Use the [configuration reference](docs/configuration.md) for supported protocols.
4. Try a disposable memory entry and read it back. Use “Hi, Pikoo” on DualEye, hold K2 on Audio Board, or use the USB console on a headless device.

Audio Board screen, touch and voice are pending bench acceptance. Camera capture and image reasoning are future work.

## Architecture and extension

```mermaid
flowchart LR
    IO[USB / Button / Wake / Audio / Display] <--> Agent[ESP32 C++ Agent]
    Agent <--> Store[(Local lists / memory / context)]
    Agent <--> Reason[Configured reasoning service]
    Agent <--> Search[Configured search service]
    Agent <--> Voice[Configured Live service]
```

The Agent validates tools and commits local changes. It applies deadlines and cancellation to network jobs. Board drivers expose the capabilities the firmware can use. Provider compatibility depends on the specific protocol and events the service implements.

[Architecture](docs/architecture.md) · [Tool contract](docs/family-tools.md) · [Plugin SDK](docs/plugin-sdk.md) · [Development and tests](docs/development.md) · [Verification and publishing](docs/release.md)

| Directory | Contents |
|---|---|
| `firmware/core` | Shared C++ session, configuration, tools and adapters |
| `firmware/plugins` | Audio, volume, DualEye, display, Wi-Fi, wake, buttons, touch, RGB and microSD |
| `firmware/boards` | Board profiles, shared pins and board I²C integration |
| `firmware/platform/esp32` | ESP-IDF entry point, transport and storage integration |
| `sdk/plugin` | Public C++ plugin contracts and registration API |
| `firmware/simulator` | Native test driver and offline eye preview |
| `tools` | Build, USB setup, validation and packaging |
| `models/hi-pikoo` | TFLite weights, checkpoint, policy and model documentation |
| `training` | Training and evaluation tooling |
| `hardware/enclosure` | DualEye STLs and bilingual offline assembly guide |

## Downloads, privacy and licenses

The published DualEye Release includes firmware/model ZIPs, an application BIN, a manifest and SHA256SUMS. The two bench ZIPs are per-build Actions artifacts. The DualEye wake weights are tracked in Git. See [model documentation](models/hi-pikoo/README.md).

DualEye standby wake audio stays local. Audio Board standby keeps capture off. Active-session audio and network task data go to the configured providers. Private NVS and exports require careful handling. See [security and privacy](SECURITY.md).

Original source, documentation and Pikoo-authored artwork use **Apache-2.0**. Wake weights and firmware containing them retain **separate non-commercial model terms** and third-party restrictions. Preserve notices and attribution when redistributing.

[LICENSE](LICENSE) · [NOTICE](NOTICE) · [Model terms](models/hi-pikoo/LICENSE.md) · [Third-party sources](THIRD_PARTY.md) · [Contributing](CONTRIBUTING.md)
