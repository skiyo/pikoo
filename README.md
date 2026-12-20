# Pikoo

**English** · [简体中文](README.zh-CN.md) · [pikoo.lol](https://pikoo.lol/) · [Documentation](docs/README.md)

> **Experimental build privacy notice** — On the Audio Board built with `--live-video`, holding K1 dials and starts the camera. Live receives video once connected. Charges may apply. Hold K3 in standby for the album. See [video controls and test limits](docs/camera.md#live-12-transport-experiment). The regular controls below apply to the default build.

**A real-time, general-purpose AI agent for children and families, running on ESP32-S3.**

Fold a paper plane together. Ask what makes it turn. The next day, ask which wing you changed. Pikoo can keep a short note about the experiment. Ask for a written flight log and an Audio Board with a card can keep the whole document, too.

**Try it** · [Family activities](docs/agent.md) → [Choose a board](#experimental-boards) → [First setup](docs/getting-started.md)

**Build it** · [Architecture](docs/architecture.md) → [Offline examples](examples/README.md) → [Plugin SDK](docs/plugin-sdk.md) · [All guides](docs/README.md)

> **Development build · 3.0.0-dev.** These examples describe implemented paths. Physical-board, provider and child speech acceptance is pending. Existing devices need a [layout check](docs/storage.md) before an upgrade.

## What Pikoo can do

Spoken examples need a voice board, Wi-Fi and a compatible Live service. Tool requests also need the reasoning service (LLM). Check the receipt before assuming a change took effect.

| Try saying | What to look for | Conditions and limits |
|---|---|---|
| “Why does the Moon change shape? Can you show me with a ball?” | [Follow up](docs/conversation-lifecycle.md) or interrupt. | Wait for the greeting on Audio Board. If it fails, check the connection. |
| “Any sky events coming up?” | Ask for the observing location, date and [sources](docs/usage.md). | LLM + Search. Check the source if results disagree. |
| “Write a poem about the Moon.” | Look for the title in [My Works](docs/files.md). | LLM, Audio Board and authorized card. An incomplete work has no successful save receipt. |
| “Where did we leave off with our plane?” | Resume from a [confirmed step](docs/context-memory.md). | Needs a saved note. Give a title if several projects fit. |
| “What could we do today?” | Pikoo may suggest continuing once and wait for a reply. | Only with a suitable note. Decline to stop suggestions this session. |
| “Tell me a story I haven't heard.” | Recent summaries help avoid familiar plots. | Limited by what was recorded. A summary cannot reproduce every word. |
| “Remember that I don't eat spicy food.” | [Save a preference](docs/usage.md) and check it later. | LLM + writable memory. Name the person on a shared device. |
| “Don't remember this.” | Cancel pending learning. Name an existing record separately to delete it. | Ambiguous targets need clarification. Bulk clearing needs confirmation. |
| “Take a photo of our model car.” | [Review it locally](docs/camera.md). Tap ✓ to ask Pikoo about the car. | Audio Board, camera, review screen and vision LLM. Successful analysis saves the original to an authorized card. |
| “What does this word mean?” | Confirm sending just the reviewed picture, then ask about the answer. | Same camera and screen, vision LLM. No card required. Cancel before sending. |
| “Turn it down and switch off the screen.” | [Check each action](docs/agent-execution.md) separately. | LLM + available plugins. A later failure can leave the new volume in effect. |

### Take a picture without leaving the conversation

Hold **K2** for one second on [Audio Board](docs/audio-board.md). Frame a leaf and tap the white shutter or **K3**. Check the picture. After 600 ms, tap the green **✓** or press **K3** again to send it for analysis. On success, Pikoo saves to an authorized card and can remember details when automatic memory is on.

**Want to talk too?** Hold **K1** for a second to start or stop Live. After 20 quiet seconds Pikoo says goodbye even with the camera open. A confirmed request holds the timer through narration. The picture stays on screen.

**Starting in standby?** Local preview keeps the radio and microphone off. Confirming analysis can start both vision and Live, with potential charges. [Try the controls](docs/camera.md) · [See how the services cooperate](docs/parallel-vision.md)

## How Pikoo works

<a id="what-runs-in-agent-core"></a>

The board owns the conversation, permissions, hardware actions and storage. Configured providers supply voice, reasoning, vision and web results. [Walk through a request](docs/agent-execution.md) · [System design](docs/architecture.md)

```mermaid
flowchart TD
    U["Speech · buttons · touch · USB"] --> S
    subgraph Board["ESP32-S3"]
      S["Session controller"] <--> A["Agent Core"]
      N["Private settings · AGENT.md"] --> A
      A --> P["Check intent and readiness"] --> T["Tools and Skills"] --> H["Hardware plugins"]
      H --> C["Local preview and review"]
      C -->|Confirm analysis| V["Vision worker"]
      V -->|Observation text| S
      C -->|Confirm save| F["File service"]
      A -->|Finished work| F
      A <--> M["RAM context · Flash SQLite"]
      A <--> B["Reasoning worker"]
    end
    F <--> D["Optional microSD"]
    S <--> L["Live voice"]
    V <-->|One JPEG and question| Q["Configured LLM service"]
    B <--> Q
    B <--> E["Search"]
```

## Memory

Ask Pikoo to remember a fact, or return to an experiment without dictating a note. A shared activity can keep its own goal, title and last confirmed step. Short-lived conversation text stays in RAM. Compact records and lists live in onboard SQLite. The adult who sets up the device can supply a private, read-only household profile through `AGENT.md`. [How recall works](docs/context-memory.md) · [Storage and backups](docs/storage.md)

## Files & creations

A poem can have a short memory and a complete Markdown file. The [Audio Board library](docs/files.md) keeps selected JPEG photos and finished writing on optional microSD. Browsing works locally. Reading a work aloud sends its text to Live after physical confirmation. Forgetting a memory leaves the file intact.

## Experimental boards

All three use ESP32-S3, 16 MiB Flash, 8 MiB octal PSRAM, USB, Agent Core and SQLite. [Board profiles](docs/hardware-profiles.md) · [Wiring](docs/hardware.md)

| Profile | Voice and wake | Display and input | Files |
|---|---|---|---|
| [Audio Board v1.1](docs/audio-board.md) | Yes | K1/K2/K3, light ring, optional rear touch display and camera | microSD, off by default |
| [DualEye 1.28](docs/dualeye.md) | Yes | BOOT and two round eye displays, no camera | None |
| [ESP32-S3 Core](docs/local-agent.md) | Off | USB, optional Wi-Fi for text | None |

## Hardware plugins and Skills

Four [core capabilities](firmware/core/README.md) cover device state, memory, time and search. The [13 plugins](firmware/plugins/README.md) cover hardware and interaction. A Skill guides the model. The device selects from [20 tools](docs/family-tools.md) across the catalog and checks each action again before running it.

**Going out?** Hold K1 + K2 together for three seconds in Audio Board standby and [add Wi-Fi by phone](docs/configuration.md#wifi-setup). Pikoo remembers the 10 most recently used networks. The radio stays off in standby.

### Hi Pikoo wake model

Audio Board boots into standby with the mic, ring, display, Wi-Fi and wake detector off by default. Hold K1 to talk. USB `extension wake on` enables local “Hi, Pikoo” detection at the cost of continuous capture and inference. DualEye retains its default local wake. [Limits](models/hi-pikoo/MODEL_CARD.md) · [Training](training/README.md)

## Try it yourself

Without a board, [prepare the host dependencies](examples/README.md) and run the speaker and viewfinder simulations from the repository root. No keys required.

```sh
bash tools/test-local-agent.sh --examples
```

With a board, [install on a new device](docs/getting-started.md) and [verify a USB record](docs/usage.md) before setting up [services](docs/configuration.md). Developers can [add a plugin](sdk/plugin/README.md) or [run the tests](docs/development.md).

## Privacy & control

<a id="open-source-and-privacy"></a>

Review [what leaves the device](SECURITY.md) together. Active speech, relevant context and limited summary excerpts may reach providers. Anyone with the card can read its files. Adults control the private configuration, automatic memory and file consent. [USB controls](docs/usb.md)

## Project status

[Development firmware](VERSION) · [Hardware acceptance](docs/stability.md) · [Build and distribution](docs/release.md) · [Contributing](CONTRIBUTING.md)

CI builds three profiles and distributes only the model-free Core package. Original code is [Apache-2.0](LICENSE). The [wake weights](models/hi-pikoo/LICENSE.md) have separate non-commercial terms. [Third-party notices](THIRD_PARTY.md)
