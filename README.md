# Pikoo

**English** · [简体中文](README.zh-CN.md) · [pikoo.lol](https://pikoo.lol/) · [Documentation](docs/README.md)

> **Camera and microphone** — Point at a safe subject before holding K1 for one second. A standard Audio Board call can send speech and sampled images to Live and incur charges. Hold K1 again to end both. Tapping K2 saves a local photo when the card is enabled and authorized.

**A real-time, general-purpose AI agent for children and families, running on ESP32-S3.**

Fold a paper plane together. Ask what makes it turn. The next day, ask which wing you changed. Pikoo can keep a short note about the experiment. Ask for a written flight log and an Audio Board with a card can keep the whole document, too.

**Try it** · [Family activities](docs/agent.md) → [Choose a board](#experimental-boards) → [First setup](docs/getting-started.md)

**Build it** · [Architecture](docs/architecture.md) → [Offline examples](examples/README.md) → [Plugin SDK](docs/plugin-sdk.md) · [All guides](docs/README.md)

[Downloads and installation](#downloads)

## What Pikoo can do

Spoken examples need a voice board, Wi-Fi and a compatible Live service. Tool requests also need the reasoning service (LLM). Check the receipt before assuming a change took effect.

| Try saying | What to look for | Conditions and limits |
|---|---|---|
| “Why does the Moon change shape?” | [Ask a follow-up](docs/conversation-lifecycle.md). | On Audio Board speak as soon as the connected cue ends. |
| “Any sky events coming up?” | Ask for the observing location, date and [sources](docs/usage.md). | LLM + Search. Check the source if results disagree. |
| “Write a poem about the Moon.” | Look for the title in [My Works](docs/files.md). | LLM, Audio Board and authorized card. An incomplete work has no successful save receipt. |
| “Where did we leave off with our plane?” | Resume from a [confirmed step](docs/context-memory.md). | Needs a saved note. Give a title if several projects fit. |
| “What could we do today?” | Pikoo may suggest continuing once and wait for a reply. | Only with a suitable note. Decline to stop suggestions this session. |
| “Tell me a story I haven't heard.” | Recent summaries help avoid familiar plots. | Limited by what was recorded. A summary cannot reproduce every word. |
| “Remember that I don't eat spicy food.” | [Save a preference](docs/usage.md) and check it later. | LLM + writable memory. Name the person on a shared device. |
| “Don't remember this.” | Cancel pending learning. Name an existing record separately to delete it. | Ambiguous targets need clarification. Bulk clearing needs confirmation. |
| “Which way is this car pointing?” | [Show the model](docs/camera.md) and turn it slowly. | Live 1.2 video, configured proxy, camera and display. Hold the subject steady. |
| “What changed?” | Compare the new view with the earlier one. | Small details can be missed. The device does not store the frames. |
| “Turn it down and switch off the screen.” | [Check each action](docs/agent-execution.md) separately. | LLM + available plugins. A later failure can leave the new volume in effect. |

### One button to call

**Hold K1 for one second** to call. Speak as soon as the connected tone ends. After about 1.5 seconds of quiet, Pikoo asks Live for a brief hello. **Tap K2** to save what was on screen when you pressed it. The call continues. Hold K1 again to hang up. After 20 seconds without conversation Pikoo says goodbye even if the scene keeps moving.

**Tap K3 in standby** to see [photos and works](docs/files.md). A star links a picture to a shared experience. Taking a photo never creates a memory or starts another model request. See [the three keys](docs/audio-board.md) and [how frames reach Live](docs/parallel-vision.md).

The screen shows the local view. Pikoo sends smaller snapshots to Live and skips some repeats when the view is still. Turn the paper plane around, hold it steady and ask which wing is folded.

## How Pikoo works

<a id="what-runs-in-agent-core"></a>

The device authorizes actions, manages memory and coordinates audio and video. Online providers handle Live conversation, reasoning and search.

```mermaid
flowchart TD
    U["Speech · buttons · touch · USB"] --> S
    subgraph Board["ESP32-S3"]
      S["Session controller"] <--> A["Agent Core"]
      N["Private settings · AGENT.md"] --> A
      A --> P["Check intent and readiness"] --> T["Tools and Skills"] --> H["Hardware plugins"]
      H --> C["Visible preview"]
      C -->|Permitted samples| S
      F["File service"]
      A -->|Finished work| F
      A <--> M["RAM context · Flash SQLite"]
      A <--> B["Reasoning worker"]
    end
    F <--> D["Optional microSD"]
    S <--> L["Live voice and video"]
    B <--> Q["Configured LLM"]
    B <--> E["Search"]
```

## Memory

Ask Pikoo to remember a fact, or return to an experiment without dictating a note. A shared activity can keep its own goal, title and last confirmed step. Short-lived conversation text stays in RAM. Compact records and lists live in onboard SQLite. The adult who sets up the device can supply a private, read-only household profile through `AGENT.md`. [How recall works](docs/context-memory.md) · [Storage and backups](docs/storage.md)

## Files & creations

The [local library](docs/files.md) keeps photos you choose and finished writing on optional microSD. Reading a work aloud sends its text to Live after physical confirmation. Forgetting an experience removes its links and leaves the files intact.

## Experimental boards

All three use ESP32-S3, 16 MiB Flash, 8 MiB octal PSRAM, USB, Agent Core and SQLite. [Board profiles](docs/hardware-profiles.md) · [Wiring](docs/hardware.md)

| Profile | Voice and wake | Display and input | Files |
|---|---|---|---|
| [Audio Board v1.1](docs/audio-board.md) | Yes | K1/K2/K3, light ring, optional rear touch display and camera | microSD, off by default |
| [DualEye 1.28](docs/dualeye.md) | Yes | BOOT and two round eye displays, no camera | None |
| [ESP32-S3 Core](docs/local-agent.md) | Off | USB, optional Wi-Fi for text | None |

**3D-print a case** · [Audio Board R6.1 with camera and display](hardware/audio-board-enclosure/README.md) (four-color 3MF and six STLs) · [DualEye 1.28](hardware/enclosure/README.md) (three STLs)

## Hardware plugins and Skills

Four [core capabilities](firmware/core/README.md) cover device state, memory, time and search. The [13 plugins](firmware/plugins/README.md) cover hardware and interaction. A Skill guides the model. The device selects from [20 tools](docs/family-tools.md) across the catalog and checks each action again before running it.

**Going out?** Hold K1 + K2 together for three seconds in Audio Board standby and [add Wi-Fi by phone](docs/configuration.md#wifi-setup). Pikoo remembers the 10 most recently used networks. The radio stays off in standby.

### Hi Pikoo wake model

Audio Board boots into quiet standby. K1 starts Live. The optional wake detector is reserved for local testing. DualEye retains voice wake. [Model limits](models/hi-pikoo/MODEL_CARD.md) · [Training](training/README.md)

## Try it yourself

Without a board, [prepare the host dependencies](examples/README.md) and run the simulator.

```sh
bash tools/test-local-agent.sh --examples
```

With a board, [install on a new device](docs/getting-started.md) and [verify a USB record](docs/usage.md) before setting up [services](docs/configuration.md). Developers can [add a plugin](sdk/plugin/README.md) or [run the tests](docs/development.md).

## Privacy & control

<a id="open-source-and-privacy"></a>

Review [data flow](SECURITY.md) together before calling. Speech, sampled video, relevant context and limited summary excerpts can reach providers. Anyone with the card can read files.

<a id="downloads"></a>

## Project status

> **[3.0.0-rc.2 · Download](https://github.com/skiyo/pikoo/releases/tag/v3.0.0-rc.2)** · [Install on the Audio Board](docs/quick-install.md) · [Build from source](docs/getting-started.md) · [Print the case](hardware/audio-board-enclosure/README.md)
>
> A release candidate for testing. The ZIP uses K1 and omits the wake detector. Wi-Fi, service credentials and a media-capable HTTPS proxy are required for video. Board, provider and child speech acceptance is pending. [Back up first](docs/firmware.md).

[Candidate version](VERSION) · [Hardware acceptance](docs/stability.md) · [Build and distribution](docs/release.md) · [Contributing](CONTRIBUTING.md)

CI builds three default boards and a separate Audio Board video profile. Only Core and the detector-free round build produce ZIPs. Original code is [Apache-2.0](LICENSE). The [wake weights](models/hi-pikoo/LICENSE.md) have separate non-commercial terms. [Third-party notices](THIRD_PARTY.md)
