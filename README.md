# 🐱 Hi Pikoo · Hardware AI Agent

**English** | [简体中文](README.zh-CN.md)

Pikoo is a hardware Agent on ESP32-S3. Every profile shares sessions, memory, tool execution and the Live, LLM and Search interfaces. Board integration defines how peripherals connect, and hardware plugins provide capabilities such as audio, display and Wi-Fi. The minimal profile verifies onboard memory over USB.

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

Check the board, peripherals and PCB revision. Follow [Quick start](docs/getting-started.md) to back up, verify and install the matching build. First use USB to write, read back across a reboot and remove a disposable memory item. For voice and online search, add networking and services using the [Configuration reference](docs/configuration.md).

The published 2.0.0 package covers the earlier DualEye baseline. Source and bench builds have their own commit identity. Audio Board has headless offline bench results. See [Verification and publishing](docs/release.md#hardware-and-build-records) for display, touch and real-service coverage. Camera capture and image reasoning are on the roadmap.

## Architecture and extension

The ESP32 platform provides USB, transport and storage. The Agent owns tasks and receipts. Board profiles select wiring and default plugins. Devices register tools using the public SDK. See [Architecture](docs/architecture.md) for the layers and two end-to-end paths.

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
