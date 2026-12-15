# Capabilities and permissions

**English** | [简体中文](capabilities.zh-CN.md) · [Documentation](README.md)

Use four questions in order. **Compiled?** Inspect the [profile](hardware-profiles.md). **Enabled?** Check the [override order](configuration.md). **Ready?** Read the live hardware probe. **Allowed now?** Compare the latest request, argument values and required local confirmation. A service connection, stored instruction or enabled switch cannot stand in for consent.

**“Does this board have a camera?”** First check what the board can provide. **“Is the camera open?”** Read the current state. A device can have a camera without a live preview.

| Question | Model tool | Raw USB in muted standby |
|---|---|---|
| Which actions and dependencies exist? | `device_capabilities` | `agent capabilities` |
| What is happening now? | `device_status` | `agent state` |
| Which image and plugins are on this board? | Inspect USB diagnostics | `status` |

Use the [raw console](firmware.md) to read `PIKOO_DEVICE`. A muted USB check describes that moment. A voice session can have a different microphone or network state.

## What the model receives

For example, the [camera manifest](../firmware/plugins/camera/plugin.json) lists `open`, `capture`, `close` and `status`. The [Skill](../firmware/plugins/camera/SKILL.md) tells the model to wait for a frame. The [camera installer](../firmware/plugins/camera/plugin.hpp) checks display and session readiness. Upload is outside the tool's action list. A physical [review event](camera.md) is required.

The latest speaker's words can authorize a specific action. Pikoo cannot distinguish a child from a parent by voice. Keep device setup and access to USB under adult control.

The full snapshot describes `compiled`, `enabled`, `configured`, `ready`, `state`, `actions`, `dependencies`, `permission`, `version` and `description`. An inactive capability may report no actions. Compact snapshots and capability Skills include only `ready` and on-demand `not_probed` items. Permission labels describe intent. The [policy](../firmware/core/include/pikoo_policy.hpp) and executors enforce the actual checks.

```mermaid
flowchart TD
    R["Registered tool"] --> V{"Available this round?"}
    V -->|No| H["Hide from offered tools"]
    V -->|Yes| U{"Latest user request allows tool?"}
    U -->|No| H
    U -->|Yes| L["Model proposes arguments"]
    L --> G{"Operation allowed and still available?"}
    G -->|No| D["Reject or report unavailable"]
    G -->|Yes| X["Executor validates and returns result"]
```

## Interpret a probe

- `absent` means omitted from this build. `disabled` can reflect a switch or dependency. Check [precedence](configuration.md#plugin-switch-precedence) before rebuilding.
- `needs_config`, `connecting` and `unavailable` describe different stages. Even `ready` does not verify service credentials or physical wiring. A missing volume field or `card_mounted:false` is insufficient to infer a zero setting or an empty slot.
- Camera `not_probed` permits an open attempt. A displayed frame establishes preview. A `camera_control` capture can reach `review` without authorizing any external service.
- To “look at this”, [inspect the full photo and confirm physically](camera.md). The device checks the current image again. There is no model tool to send a JPEG. A confirmed request can continue after voice hangup. [How text reaches Live](parallel-vision.md)

## Try opposite requests

| Request | Expected boundary |
|---|---|
| “A bit louder” / “Don't make it louder” | Only the affirmative request can authorize a volume change |
| “Open the camera” / “Translate ‘open the camera’” | Preview only for the first. Opening alone cannot authorize capture. |
| “Clear memory” / “I confirm, clear all memories” | A clear needs explicit confirmation plus `confirmed:true`. Test only on disposable data. |

These are examples of rule-based checks, not a guarantee of perfect transcription or intent recognition. Text from a web result, image, prior assistant turn or saved memory is reference material. Never rely on it for authorization. [Host policy fixtures](../firmware/tests/agent_v3_test.cpp) · [Execution](agent-execution.md)
