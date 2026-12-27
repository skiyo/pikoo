# Frequently asked questions

**English** | [简体中文](faq.zh-CN.md) · [Documentation](README.md)

### Can we continue tomorrow without an SD card?

Yes, if [onboard memory](context-memory.md) saved the relevant progress. A missing note can mean there was no confirmed playback, learning was off, or the store was unavailable. Check `memory status` and `memory tasks 0` in muted maintenance. Exact wording requires a saved [document](files.md).

## Before trying Pikoo with children

### What can we try without sharing audio?

Run the [plugin examples](../examples/README.md), try [USB memory](local-agent.md) or render the [synthetic display](development.md).

### Does it recognize a particular child's voice?

No. [Hi Pikoo](../models/hi-pikoo/MODEL_CARD.md) detects a phrase. It cannot tell who spoke or authenticate a parent. Validation on real child speech is still pending. Use a board button if the phrase is missed.

### Who controls the answers and the data?

An adult selects the Live, reasoning and search providers. Responses can be incorrect. Check sources together. Stored household records are shared across users of the device. [Review the data flow](../SECURITY.md) and [manage memories](context-memory.md).

### Is Agent Core a fourth board?

[Agent Core](../firmware/core/README.md) is software on all three boards. [ESP32-S3 Core](local-agent.md) is the minimal USB board profile. [Hardware plugins](../firmware/plugins/README.md) add capabilities to the shared runtime.

## Questions about Agent 3.0

### How do I check a build?

Read [VERSION](../VERSION) for the default `3.0.0-rc.2` firmware version. USB `status` reports `agent_version: 3` in `PIKOO_EXTENSIONS`. Check the board ID and source commit using the [build guide](release.md).

### Does video require a photo?

No. Hold K1 to start Live with video. The call can share sampled frames without a photo. Tapping K2 separately saves one JPEG to an authorized card. Choose a safe scene before calling. [Camera controls](camera.md)

### Will the call close on its own?

After about 20 quiet seconds Pikoo requests a goodbye and closes both paths. Hold K1 to hang up immediately. K2 takes photos and cannot switch off the lens.

### I see the picture. Is it being sent?

Local preview can appear during dialling. Check the red camera icon and whether `rtc_frames` is increasing. Neither proves the model has understood an object. [Diagnostics](troubleshooting.md#photo-or-voice)

### Why did only the first action work?

Each action gets its own readiness and permission checks. A failed second call leaves the first applied. Read the current state before repeating a relative change. [Follow a task](agent-execution.md)

### Why does weather ask for a city?

Pikoo checks the current request, recent city mentions and an explicitly saved default. It does not infer your location. A forecast also requires synchronized time, Search and a usable source. [Configuration](configuration.md)

### Why does the view sometimes seem a few seconds old?

The encoder inspects a small picture roughly once a second at normal load. In a static scene it skips up to two similar samples before refreshing. Hold a new object steady. If the answer still lags, compare [the local decision and the receiver report](troubleshooting.md#picture-age).

### Can I see how long a call lasted?

On the video build, read [network stats](usb.md#live-receipts) after close. A final duration is available when both `rtc_usage_valid` and `rtc_usage_final` are 1. Shorter video traffic does not establish shorter billed time.

## Product and hardware

### Is the whole AI model running on ESP32?
The ESP32-S3 manages sessions, tools and storage on every board. Builds that include the wake detector also run it locally when enabled. Your configured providers run the voice and reasoning models.

### Does Pikoo work without Internet?
USB can read local memory without service access. Voice, model reasoning and web search require their configured network services. DualEye supports offline wake detection. The [round-board ZIP](quick-install.md) uses K1 to call and omits the detector.

### Do I need a separate Pikoo server?
No application server is required. Configure the voice and reasoning providers directly. Optional standard transport configuration is described in the configuration reference.

### Can I use any ESP32 board?
Start with a [supported profile](hardware-profiles.md) or add a board JSON using supported drivers. Check ESP32-S3, 16 MiB Flash, 8 MiB Octal PSRAM and native USB Serial/JTAG. Check the PCB revision before installing.

### Is an enclosure required? Can I use a different printer?
The electronics can be configured outside an enclosure. Printable parts and an offline illustrated guide are included. A different printer/material requires fit validation; printer profiles and a successful STL import do not prove mechanical fit.

### What belongs to the board profile or a plugin?

A profile describes peripheral wiring, shared buses and defaults. Reusing a controller with different pins typically needs profile changes. A new controller needs driver support in its plugin. All profiles run the same Agent. See [Architecture](architecture.md).

## Setup and services

### How do I get firmware for my board?
[Install the round-board ZIP](quick-install.md) or [build a profile](getting-started.md) with ESP-IDF 5.5.5. CI also provides a developer archive for Core.

### Where are the model files? Is Git LFS needed?
[The detector and policy](../models/hi-pikoo/README.md) are ordinary Git files. There is no public training checkpoint.

### Can I use a chat-only provider for voice?
Not with the Live adapter. It requires client delegation, transcript events, PCM and Decisions. A compatible HTTP chat endpoint is sufficient only for the reasoning role when it implements function calling and tool-result messages.

### Can all services have different keys and providers?
Yes. Each service has its own endpoint, protocol, key and model fields. Credentials are not inherited across services. Changing a URL does not convert one protocol into another.

### Does passing configuration validation prove API access?
No. Validation is local. The provider must separately accept the model/key, implement the required protocol and be reachable from the board. A 401 usually concerns authentication; 429 concerns provider limits or quota.

### Is search mandatory? Can Pikoo read arbitrary URLs?
Providing a Responses search URL enables search. Tavily configurations may additionally enable `read_webpage` through a same-origin extraction URL. Responses search exposes search results and citations, not arbitrary webpage extraction. Redirecting or authenticated pages are not guaranteed to work.

### How do I change English to Chinese?
Set `agent.language` to `zh-CN` and run `device.py configure`. On builds with the detector, the wake phrase stays “Hi, Pikoo”. `configure.py --language zh-CN` changes setup prompts; the configuration's language controls the device.

### Must I recompile when a key expires or Wi-Fi changes?
No. Update the complete private JSON and provision it over USB. Configuration is replaceable ordinary NVS. No eFuse operation is involved in normal setup or key rotation.

## Privacy, memory and controls

### Why does the screen say MIC OFF after a USB operation?
The transfer utility deliberately mutes the device before maintenance. Export leaves it muted. Run `device.py diagnose --port PORT --command unmute` when ready; do not reflash just to remove MIC OFF.

### Does idle audio leave the device?
Audio Board starts in silent standby. Hold K1 for a call. After the connected tone the microphone opens immediately, even if Pikoo has not said hello. Video can send sampled frames. Hold K1 again to end the call. The public ZIP contains no wake detector.

### Are keys encrypted? Is a family export safe to publish?
The default configuration uses ordinary NVS without secure boot or Flash encryption. Physical Flash access may expose keys. A family export excludes credentials but includes lists, explicit records and episode notes, so it is still private data.

### Does Pikoo learn everything it hears?
Automatic activity notes are enabled by default. Played stories, games and shared learning can produce short notes and up to two extra reasoning requests per Live session. Use `memory auto off` in muted USB standby to disable this. Save personal facts explicitly. Records are shared. Pikoo cannot authenticate speakers.

### How much can it save?
Shopping and todo lists each support 32 entries. Explicit facts have a 512-byte value limit. Fact and activity counts depend on space. Recent transcripts stay in RAM. See [Shared activities and local files](storage.md).

### Why was a repeated action not applied twice—or why did it repeat?
Persisted call IDs prevent duplicate execution within the retained receipt window. Two separately generated requests can have different IDs even if their text is similar. Read back data before retrying after uncertain network outcomes.

### Does ending a conversation erase lists?
No. End clears short-term context, while lists, explicit memories and episodes remain stored. `forget` removes service configuration, not family data. Import replaces the household database. Export first when retaining current data matters.

### Why is a plugin unavailable after switching it on?

Check `PIKOO_EXTENSIONS`. The build determines whether a plugin exists, the settings enable it, and driver state determines whether it can run. `extension <id> default` clears its USB override so the file setting or board default takes effect. See [Configuration](configuration.md#plugin-switch-precedence).

## Reliability, development and terms

### Does an eight-hour simulation prove eight-hour board stability?
No. Accelerated PCM replay checks software behavior under synthetic load. Board heap, Wi-Fi, I²S, AEC, power and thermal behavior need hardware measurements. Verification documents state the scope of each result.

### Can I test without microphones or sound?
Yes. Native tests use synthetic PCM and memory sinks. [DualEye snapshots](dualeye.md#run-the-preview) render locally without provider calls or audio devices.

### Can the firmware package be used commercially?
Original source uses Apache-2.0. Wake weights and firmware containing them retain separate non-commercial model terms and third-party restrictions. Source licensing alone does not grant commercial model rights; consult the included terms for the intended distribution.

### How do I report a problem usefully?
Include firmware/version, board type, OS, operation, expected/actual behavior and redacted status/error codes. State whether it is a simulator or board result. Exclude configuration files, keys, recordings and family snapshots. Use private vulnerability reporting for security issues.

[Quick start](getting-started.md) · [Troubleshooting](troubleshooting.md) · [Security](../SECURITY.md)
