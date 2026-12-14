# Pikoo documentation

**English** | [简体中文](README.zh-CN.md)

Pikoo is a real-time AI agent for children on ESP32-S3 hardware. A parent or builder chooses the board, enables plugins and connects services. Start with one interaction you can check together.

| I want to… | Start here | First result |
|---|---|---|
| See how Pikoo works | [What Pikoo can do](../README.md#what-pikoo-can-do) → [Activities for families](agent.md) | Pick an activity and the hardware it needs. |
| Try the code without a board | [Run the examples](../examples/README.md) | Get a volume receipt and a simulated preview. |
| Build my first device | [Choose hardware](hardware-profiles.md) → [Check the wiring](hardware.md) → [Install](getting-started.md) | Read a saved record back over USB. |
| Add a capability | [Plugin catalog](../firmware/plugins/README.md) → [SDK tutorial](plugin-sdk.md) | Trace a Skill from its manifest to a tool call and a receipt. |

## Use Pikoo together

- [Daily use](usage.md) covers shared memories, lists, web questions and physical controls. Review [where data goes](../SECURITY.md) before connecting providers.
- [Audio Board](audio-board.md) combines voice with [local photo review](camera.md). [DualEye](dualeye.md) renders expressions. [ESP32-S3 Core](local-agent.md) is the minimal USB experiment.
- [Conversation lifecycle](conversation-lifecycle.md) explains when the microphone is active and what interrupt, end and mute do. [FAQ](faq.md)

## Understand the hardware agent

- [Agent Core](../firmware/core/README.md) → [Architecture](architecture.md) → [Trace a task](agent-execution.md)
- [Hardware plugins and Skills](../firmware/plugins/README.md) → [Capabilities and permissions](capabilities.md) → [All 20 tools](family-tools.md)
- [Shared memory and context](context-memory.md) · [Hi Pikoo wake detector](../models/hi-pikoo/README.md) · [Evaluation and limits](../models/hi-pikoo/MODEL_CARD.md)

## Build and experiment

- [Development and tests](development.md) · [Add a board](hardware-profiles.md) · [Plugin SDK](../sdk/plugin/README.md) · [Train and evaluate a detector](../training/README.md)
- [Optional DualEye enclosure](../hardware/enclosure/README.md) · [Connection sounds](../firmware/plugins/interaction/prompts/README.md)

## Maintain and share

- [Configuration fields](configuration.md) · [Firmware, USB and recovery](firmware.md) · [Troubleshooting](troubleshooting.md)
- [Build and distribution](release.md) · [Public checks](public-audit.md) · [Contributing](../CONTRIBUTING.md) · [Source license](../LICENSE) · [Weights](../models/hi-pikoo/LICENSE.md) · [Third-party terms](../THIRD_PARTY.md)

Run commands from the repository root unless noted. Replace `PORT` with the device's USB port and keep private files outside Git. The documentation language switch does not change the device language.

- [Shared activities and local files](storage.md)
