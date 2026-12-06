# Pikoo documentation

**English** | [简体中文](README.zh-CN.md)

- **First device**　[Board profiles](hardware-profiles.md) → [Quick start](getting-started.md) → [Offline USB memory](usage.md#try-the-local-tools).
- **Device maintenance**　[Firmware and USB](firmware.md) → [Configuration](configuration.md) → [Troubleshooting](troubleshooting.md).
- **Board integration**　[Architecture](architecture.md) → [Wiring](hardware.md) → [Add a board profile](development.md#add-or-change-a-board-profile).
- **Plugin development**　[Plugin SDK](plugin-sdk.md) → [Tool contract](family-tools.md) → [Development checks](development.md#run-silent-software-checks).
- **Find verification**　[Verification and publishing](release.md) indexes current builds, bench runs and historical evidence.

## Documentation map

| Guide | What it covers |
|---|---|
| [Quick start](getting-started.md) | Download, back up, install and verify offline memory |
| [User guide](usage.md) | Controls by profile, voice and USB examples |
| [Configuration reference](configuration.md) | Every field, limit, service role and protocol requirement |
| [FAQ](faq.md) | Hardware, services, privacy, models and reliability |
| [Troubleshooting](troubleshooting.md) | Symptoms, diagnostics and recovery decisions |
| [Board profiles](hardware-profiles.md) | Profile selection, extension switches and bench checks |
| [Hardware](hardware.md) | Board target, pins, assembly and electrical checks |
| [Firmware and USB](firmware.md) | Build, update, configure, export/import and restore |
| [Capabilities](agent.md) | Supported tasks and acceptance examples |
| [Architecture](architecture.md) | Ownership, adapters, scheduling, cancellation and storage |
| [Plugin SDK](plugin-sdk.md) | Plugin registration, tools, Skills and receipts |
| [Tools](family-tools.md) | Lists, memory, body tools, search and execution receipts |
| [Context and memory](context-memory.md) | Capacity, lifetime, receipts and backup boundaries |
| [Conversation lifecycle](conversation-lifecycle.md) | States, interruption, farewell, mute and reconnect |
| [Dual eyes](dualeye.md) | Expression priority, mounted direction, backlight and offline preview |
| [Development](development.md) | Environment, repository map, tests and extensions |
| [Verification and publishing](release.md) | Evidence scope, packaging, checksums and release process |
| [Public repository quality](public-audit.md) | Publication checks, privacy and license boundaries |

## Specialist material

[Enclosure and printing](../hardware/enclosure/README.md) · [Wake model](../models/hi-pikoo/README.md) · [Training](../training/README.md) · [Security](../SECURITY.md) · [Contributing](../CONTRIBUTING.md)

The product defaults to English. Guide pages link their English and Chinese versions. Read archived evidence with its recorded version. Commands use placeholders such as `PORT` and `/absolute/private/device.json`; replace them locally. Run commands from the repository/package root unless specified otherwise. A documented feature means implemented support, not compatibility with every provider or board.
