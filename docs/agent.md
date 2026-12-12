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

Volume and display tools require ready hardware. DualEye supports expressions, gaze and individual blinks. Audio Board offers on-demand local preview with physical confirmation for sending a photo.

## Availability and cost

Wake and display behavior are local; conversation consumes the configured voice/reasoning services. Backend work is limited to four rounds and 30 seconds, so a complex open-ended task may end with a timeout instead of completing. Search has its own eight-second budget. API prices and access are controlled by providers, not by the firmware. Configure project limits with your provider and start with search disabled if it is unnecessary.

## Acceptance examples

A useful functional check reads a list, adds a disposable entry, reads it back, removes it and verifies it is absent. Separately check memory, cancellation and search. Use a fresh snapshot for tests; never assume examples are safe to run against valuable data. The [FAQ](faq.md) explains offline use, identities and repeated requests.

## Agent 3.0

Live receives a capability summary at connect. Each reasoning round refreshes tools and Skills. At dispatch the device checks the current request and readiness again. Calls execute in order. Completed changes survive later failures. Use `device_capabilities` for permissions and `device_status` for measurements. Website, photo and memory content cannot grant device permissions.

In muted standby use USB `agent capabilities` and `agent state`. Camera state `not_probed` permits an open attempt. A visible frame is required to report preview. An unmounted card does not prove that the slot is empty.

[Host fixtures](../firmware/tests/agent_v3_test.cpp) exercise 25 intents in Chinese and English with four requests and four negative, conditional or quoted variants per language. These 400 permission checks use supplied arguments. Measure model selection, parameter accuracy, live speech and physical camera behavior separately.
