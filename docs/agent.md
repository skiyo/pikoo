# Agent capabilities

**English** | [简体中文](agent.zh-CN.md)

Every profile uses the same device-side Agent. It owns sessions, onboard memory and tool execution. Live provides voice and interaction signals. LLM selects tools for the current task. Search returns information and sources. Ready hardware plugins supply device actions. The minimal configuration supports offline USB memory. See [Architecture](architecture.md).

| Capability | Device behavior |
|---|---|
| Interaction and privacy | Local standby wake on DualEye and Audio Board. Headless profiles use USB. Mute disables capture |
| Conversation | Greeting, follow-up context, interrupt/cancel, preset-specific idle timeout and farewell drain |
| Local organization | Shopping/todo lists and explicitly requested memory changes |
| Body control | Explicit gain/backlight adjustments, timed expressions, single-eye blinks and gaze, reported from actual receipts |
| Retrieval | Built-in search tool with replaceable providers and source links. Webpage extraction depends on its adapter |
| Recovery | Reconnect without old audio replay; USB configuration and snapshot transfer |

Tools declare a name, description and JSON argument schema. Their executor validates arguments and applies bounded operations. Write call IDs and state commit together. Clearing requires confirmation; ambiguous changes should be clarified. A successful saved mutation remains saved if later network work fails. Deduplication covers stored call IDs, not arbitrary semantically equivalent requests with different IDs.

The device is shared, with no speaker identity inference, background automatic memory learning, multi-device synchronization or pre-integrated home automation. Network model access is required for conversation.

## Choosing a task

Use this page as the feature contract. Start with [everyday examples](usage.md), then consult [tool semantics](family-tools.md) before extending behavior. A model can describe many actions, but the device can execute only registered tools. Ask for clarification when the requested mutation is ambiguous; an answer is not proof of a committed write.

The volume tool requires a ready volume plugin and audio output. A ready display exposes backlight control. DualEye adds expressions, gaze and individual blinks. On Audio Board, touch is available for bench diagnostics and the RGB ring follows the voice session. Gaze is drawn by the display plugin. Camera registration and readiness are simulator-only; shipped builds report `absent`. See [tools](family-tools.md) for receipts and [board profiles](hardware-profiles.md) for the installed capabilities.

## Availability and cost

Wake and display behavior are local; conversation consumes the configured voice/reasoning services. Backend work is limited to four rounds and 30 seconds, so a complex open-ended task may end with a timeout instead of completing. Search has its own eight-second budget. API prices and access are controlled by providers, not by the firmware. Configure project limits with your provider and start with search disabled if it is unnecessary.

## Acceptance examples

A useful functional check reads a list, adds a disposable entry, reads it back, removes it and verifies it is absent. Separately check memory, cancellation and search. Use a fresh snapshot for tests; never assume examples are safe to run against valuable data. The [FAQ](faq.md) explains offline use, identities and repeated requests.
