# What can my Pikoo do?

**English** | [简体中文](agent.zh-CN.md) · [Documentation](README.md)

Start with the task you want to complete. All three boards run the same Agent. Available actions depend on the installed build, physical hardware, current plugin state and configured services.

| Task | What you need | What you can verify |
|---|---|---|
| Keep a fact across restarts | USB, muted standby, writable onboard storage | [Read the same ID after reboot](usage.md#try-the-local-tools) |
| Manage shopping and to-do lists | LLM over USB, or Live and LLM by voice | Ask for the list again and check the exact text |
| Ask about a setting or change it | Ready plugin, explicit request for changes | Read actual gain or brightness and check the save result |
| Talk and interrupt | Audio Board or DualEye with Wi-Fi, Live and audio | [Check when the microphone is active](conversation-lifecycle.md) |
| Read a page | Audio Board, working camera and display. Sending needs an image-capable Responses LLM. | [Review locally and confirm](camera.md), then check the displayed answer |
| Tell the time or check a forecast | Synced clock and LLM. Weather also needs a city and Search. | Check the local date, place and cited source |
| Find current web information | LLM and enabled Search | Open the returned sources and check their dates |

## A task with two steps

Say “a bit louder, then turn off the screen.” On a ready board, the model can request a +3 dB change and screen sleep. At the gain ceiling, the first step may already be at its limit. If a later step fails, ask for the current state before repeating a relative adjustment. [Trace the receipts](agent-execution.md).

## Boundaries worth knowing

- Wake detection and storage run locally. Conversation and reasoning use configured services, which may charge per request or connection. No offline chat model ships in the firmware.
- Household records are shared. Pikoo does not identify speakers, continuously learn from background conversations or synchronize records between devices. Specify whose preference you mean.
- A command quoted from a page or a saved note cannot grant permission. A physical switch controls power. There are no built-in alarms, arbitrary shell commands or general home automation.
- [Capabilities and permissions](capabilities.md) explains availability. [Verification](release.md) separates code support from the tests performed on a specific image.
