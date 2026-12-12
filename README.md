# 🐱 Hi Pikoo · Hardware AI Agent

**English** | [简体中文](README.zh-CN.md)

Pikoo is a hardware Agent on ESP32-S3. All profiles share sessions, onboard memory, tool dispatch and the Live, LLM and Search interfaces. Each firmware build selects drivers, wiring and interaction through a board profile in JSON. The minimal Agent can use local memory over USB.

- **Install for the first time** [Choose a board, download and back up](docs/getting-started.md) → [Verify offline memory](docs/usage.md#try-the-local-tools)
- **Use or maintain a device** [Everyday controls](docs/usage.md) · [Firmware updates and backups](docs/firmware.md)
- **Add a board or a driver** [Add a JSON profile](docs/development.md#add-or-change-a-board-profile) · [Plugin SDK](docs/plugin-sdk.md) · [All documentation](docs/README.md)

![DualEye Pikoo enclosure concept](docs/images/pikoo-enclosure.webp)

## Pick a board profile

| Profile | Interaction |
|---|---|
| DualEye 1.28 | Local “Hi, Pikoo” wake, BOOT button and expressive dual eyes |
| Audio Board v1.1 | Battery power-on greeting, local standby wake with K2 for conversation and K1 for photos. SKU 30499 LCD, touch diagnostics, RGB status and optional microSD |
| Core only | USB text and local memory on an ESP32-S3 with native USB, 16 MiB Flash and 8 MiB octal PSRAM |

All profiles include persistent memory and search. Search needs a configured provider. Optional body tools depend on the drivers enabled and ready on the device. Set `agent.language` to `zh-CN` for Chinese dialogue. The DualEye wake phrase remains English.

## Install and use

Follow the [quick start](docs/getting-started.md) to select firmware and installer from the same commit, back up the board, run the preflight and install. First write a temporary memory over USB, restart, read it back and remove it. Then configure Wi-Fi, voice or search as needed.

All three profiles have separate GitHub Actions bench ZIPs. Commit `1701f4b` passed simulator, firmware build and artifact checks. Hardware acceptance for its images is pending. Release 2.0.0 is the earlier DualEye baseline. See [camera controls](docs/usage.md#camera) for the Audio Board OV5640 workflow. [Verification and publishing](docs/release.md#hardware-and-build-records)

## Architecture and extension

The ESP32-S3 platform supplies boot, tasks, USB, storage and shared buses. The Agent calls capabilities such as `volume` to adjust output gain. Drivers implement specific chips, such as ES8311 playback and ES7210 capture. The board JSON connects drivers to logical roles and interaction presets. [Architecture and request flow](docs/architecture.md) · [Tool contracts](docs/family-tools.md)

| Directory | Contents |
|---|---|
| `firmware/core` | Shared C++ session, configuration, tools and adapters |
| `firmware/plugins` | Capabilities, chip and bus drivers, and interaction presets |
| `firmware/boards` | JSON profiles for buses, pins, logical roles and extension defaults |
| `firmware/platform/esp32` | ESP-IDF boot, tasks, USB, transport, storage and bus resources |
| `sdk/plugin` | Public C++ plugin contracts and registration API |
| `firmware/simulator` | C++ interaction and fake-driver fixtures, and the browser eye preview |
| `tools` | Build, USB setup, validation and packaging |
| `models/hi-pikoo` | TFLite weights, checkpoint, policy and model documentation |
| `training` | Training and evaluation tooling |
| `hardware/enclosure` | DualEye STLs and bilingual offline assembly guide |

## Downloads, privacy and licenses

[December 11 wake candidate](models/hi-pikoo-20261211/MODEL_CARD.md) · Opt-in non-commercial build for Audio Board testing.

The published DualEye Release includes firmware/model ZIPs, an application BIN, a manifest and SHA256SUMS. The GitHub Actions run supplies bench ZIPs for all three profiles. The approved Hi Pikoo wake weights are tracked in Git. See [model documentation](models/hi-pikoo/README.md).

DualEye and Audio Board standby wake audio stays on the device. Active-session audio and network task data go to the configured providers. Private NVS and exports require careful handling. See [security and privacy](SECURITY.md).

Original source, documentation and Pikoo-authored artwork use **Apache-2.0**. Wake weights and firmware containing them retain **separate non-commercial model terms** and third-party restrictions. Preserve notices and attribution when redistributing.

[LICENSE](LICENSE) · [NOTICE](NOTICE) · [Model terms](models/hi-pikoo/LICENSE.md) · [Third-party sources](THIRD_PARTY.md) · [Contributing](CONTRIBUTING.md)
