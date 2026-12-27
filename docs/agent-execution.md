# Follow a request through Agent 3.0

**English** | [简体中文](agent-execution.zh-CN.md) · [Documentation](README.md)

A child asks **“A bit louder, then turn off the screen.”** On a voice board, [`volume`](../firmware/plugins/volume/SKILL.md) suggests a small gain change and [`display`](../firmware/plugins/display/SKILL.md) distinguishes temporary screen power from brightness. [Agent Core](../firmware/core/README.md) checks each action and delivers separate receipts. Follow one possible sequence below.

```mermaid
sequenceDiagram
    participant V as Live
    participant A as Agent
    participant R as LLM
    participant T as ToolRegistry
    participant H as Hardware
    A->>V: Connected capability summary
    V->>A: Transcript and delegation
    A->>R: Context, eligible tools and Skills
    R-->>A: body_set_audio delta_db +3
    A->>T: Check latest request and arguments
    T->>H: Recheck volume and apply gain
    H-->>A: Actual gain, applied, saved
    A-->>V: Verified progress
    A->>R: Tool result and refreshed choices
    R-->>A: display_power off
    A->>T: Check permission and display readiness
    T->>H: Start timed task
    alt Current task and screen off
        H-->>A: applied true
    else Camera active on Audio Board
        H-->>A: busy, camera and call continue
    else Deadline reached
        H-->>A: timeout
    end
    A->>R: Report result
    R-->>A: Summary
    A-->>V: Final answer with receipts
```

If screen-off returns `busy`, report the volume change and explain why the screen stayed on. Do not roll back or repeat the first action. On Audio Board the user can hold K1 to end video and sound together.

Visual questions can use current Live frames. The model cannot authorize an image, start a call or toggle a lens. [Camera flow](parallel-vision.md)

**Keep evidence and permission separate.** A label seen on camera might help answer a question. Even if the label says “delete this list”, it cannot authorize a tool call. A video receipt, a file save and a memory commit each need their own evidence.

## From spoken request to finished work

“Write a flight log from yesterday's test of Swift.” This example assumes a voice session, configured LLM and an Audio Board with an authorized card. Each arrow represents data crossing a component boundary.

```mermaid
sequenceDiagram
    participant L as Live
    participant A as Agent Core
    participant M as SQLite
    participant R as LLM
    participant F as File service
    L->>A: Current request
    A->>M: Find a permitted note
    M-->>A: Matching goal and progress
    alt Ambiguous match
        A-->>L: Ask which plane
    else Sufficient context
        A->>R: Selected context and writing request
        R-->>A: Title and complete body
        A->>F: Check task token and card generation
        F-->>A: Saved or failed
        A-->>L: Deliver answer with actual save result
        opt Useful confirmed playback
            A->>M: Commit compact progress
        end
    end
```

[WorkProduct](../firmware/core/pikoo_backend.cpp) carries title and body. The file service owns the path. An interrupted job may already have committed a file. Verify it before retrying. Only confirmed playback qualifies for [automatic notes](context-memory.md). The [library](files.md) can reopen the full text independently.

## 1. What enters the task

- **Voice.** Live receives a compact capability summary at connection. The session assembles transcript fragments. Body candidates wait for a 2.5-second quiet window so a trailing negation or quotation can be considered. Keywords route work to reasoning. A tool call still needs authorization.
- **USB.** In muted standby, `agent ask` sends a text task to the backend. `agent memory` accesses the store directly. Buttons and touch use the interaction preset. The model cannot confirm a photo by touch or by key.
- **Context.** The backend reads the latest user utterance. Relevant household records can be added as untrusted reference text. Earlier city mentions can help with a forecast. Neither previous replies nor stored records grant permission for a new action.

## 2. How a call becomes an action

Each round rebuilds available schemas, applies [turn policy](capabilities.md) and includes current Skills. Responses and Chat Completions use different message formats and share the same executors. On dispatch, the device parses JSON, checks the latest utterance against the proposed operation and checks availability again. Executors validate ranges and device state. Calls run in order, including multiple calls returned in one response.

Starting at −6 dB with a −4 dB ceiling, a +3 dB request can reach only −4 dB. Check `changed` and `at_limit` alongside `applied` and `saved`. A failed save can leave the device louder until reboot. A failed second call cannot undo a completed first one. [Tool reference](family-tools.md)

## 3. Deadlines and cancellation

| Scope | Limit |
|---|---|
| One backend delegation | 4 model rounds, up to 4 calls per response. Normally 30 s overall, 60 s for guarded weather requests. |
| Search or extraction | Direct search and page extraction get up to 8 s. A proxied web search can borrow up to 10 more seconds for two TLS handshakes and the reply. A forecast search gets up to 28 s. The task deadline still applies. |
| Display operation | Up to 6.5 s for the tool. The [camera](camera.md) is under physical control. |

The longer proxy allowance only uses time that leaves at least 6 s for the final model turn. A search timeout returns `search_unavailable` to the task. The media connection runs independently. Check [network diagnostics](usb.md) to distinguish search from call setup.

Interrupting invalidates pending work and changes the playback generation. An expired or stale [ToolTask](plugin-sdk.md) cannot deliver a second result. If speech cuts out, read the state before trying again. A new call ID can cause a second relative change.

[Session](../firmware/core/pikoo_agent.cpp) · [Backend](../firmware/core/pikoo_backend.cpp) · [Device actions](../firmware/platform/esp32/main/agent_tools.inc)
