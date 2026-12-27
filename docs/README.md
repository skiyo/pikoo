# Pikoo documentation

**English** · [简体中文](README.zh-CN.md) · [Pikoo](../README.md)

[Downloads](#downloads) · [What a call shares](parallel-vision.md) · [Privacy controls](../SECURITY.md)

**For families** · [Pick an activity](agent.md) → [Choose a board](hardware-profiles.md) → [Wire it](hardware.md) → [First setup](getting-started.md) → [Try a local record](usage.md#try-the-local-tools).

**For developers** · [Run the offline examples](../examples/README.md) → [Trace a request](agent-execution.md) → [Understand the system](architecture.md) → [Extend a board](plugin-sdk.md).

> Already running Pikoo? [Identify the storage layout](storage.md) before flashing. Use only the migration preflight until power-loss and readback tests pass on spare hardware.

## Use Pikoo together

| I want to… | Read | Check the result |
|---|---|---|
| Talk or interrupt | [Audio Board](audio-board.md) · [DualEye](dualeye.md) · [Session lifecycle](conversation-lifecycle.md) | Recognize listening, playback, standby and mute. |
| Continue a project | [Everyday controls](usage.md) · [Context and memory](context-memory.md) | Find a saved step, correct it or ask to forget it. |
| Show an object | [Video calls](camera.md) · [Media flow](parallel-vision.md) | Check the mic and lens separately. |
| Reopen a photo or work | [Album and library](files.md) · [Storage](storage.md) | Check the local file and memory separately. |
| Control what is shared | [Data flow](../SECURITY.md) · [Settings](configuration.md) · [FAQ](faq.md) | Check the provider, consent and deletion scope. |

## Understand the hardware agent

- [Agent Core](../firmware/core/README.md) → [Architecture](architecture.md) → [Execution and cancellation](agent-execution.md)
- [Plugin catalog](../firmware/plugins/README.md) → [Discovery and authorization](capabilities.md) → [Tool contracts](family-tools.md)
- [Memory policy](context-memory.md) → [SQLite, Flash and migration](storage.md) · [Live, LLM and Search](configuration.md)

### Trace a video call

[Configure Live](configuration.md) → [Follow the media](parallel-vision.md) → [Check USB evidence](usb.md)

## Build and experiment

- [Minimal USB board](local-agent.md) · [New board profiles](hardware-profiles.md) · [SDK v1](../sdk/plugin/README.md) · [Plugin tutorial](plugin-sdk.md)
- [Wake model](../models/hi-pikoo/README.md) · [Model card](../models/hi-pikoo/MODEL_CARD.md) · [Training](../training/README.md) · [Audio cues](../firmware/plugins/interaction/prompts/README.md)
- 3D printing · [Audio Board R6.1](../hardware/audio-board-enclosure/README.md) · [DualEye enclosure](../hardware/enclosure/README.md)

## Maintain and share

- [USB commands](usb.md) · [Firmware and recovery](firmware.md) · [Troubleshooting](troubleshooting.md) · [Session traces and hardware acceptance](stability.md)
- [Development and tests](development.md) · [Release checks](release.md) · [Public audit](public-audit.md) · [Contributing](../CONTRIBUTING.md)
- [Source license](../LICENSE) · [Model terms](../models/hi-pikoo/LICENSE.md) · [Third-party notices](../THIRD_PARTY.md)

Run commands at the repository root. Replace `PORT` with the board's USB port. Keep private files outside Git. Language links switch the documentation only.

<a id="downloads"></a>

## Downloads and versions

**[3.0 RC 2](https://github.com/skiyo/pikoo/releases/tag/v3.0.0-rc.2)** · [Precompiled Audio Board installation](quick-install.md) · [Backups and recovery](firmware.md) · [What changed](release.md#media-changes)
