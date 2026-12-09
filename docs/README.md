# Pikoo documentation

**English** | [简体中文](README.zh-CN.md)

- **Set up a board** [Choose and install](getting-started.md) → [Test offline memory](usage.md#try-the-local-tools) → [Configure online services](configuration.md)
- **Operate or maintain it** [Controls and USB commands](usage.md) → [Firmware and backups](firmware.md) → [Diagnose by status](troubleshooting.md)
- **Rewire supported chips** [Architecture](architecture.md) → [Wiring](hardware.md) → [Add a JSON profile](development.md#add-or-change-a-board-profile)
- **Add a chip or model tool** [Plugin SDK](plugin-sdk.md) → [Tool contracts](family-tools.md) → [Simulate hardware and shutter](development.md#simulate-a-profile-and-shutter)
- **Verify or download firmware** [Acceptance records and CI bench ZIPs](release.md#hardware-and-build-records)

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
