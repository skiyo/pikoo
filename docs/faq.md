# Frequently asked questions

**English** | [简体中文](faq.zh-CN.md) · [Documentation](README.md)

## Questions about Agent 3.0

### Why does my image still say 2.0.0?

The firmware version and Agent generation are independent. Look for `agent_version: 3` in `PIKOO_EXTENSIONS` and compare the source commit. [Version guide](migration.md)

### Can speech alone send a photo?

No. Speech can start local preview or capture. After the photo has been fully displayed for 600 ms, confirm with K1 or the touch control. Failed submissions need a fresh confirmation. [Camera workflow](camera.md)

### Why did only the first action work?

Each action gets its own readiness and permission checks. A failed second call leaves the first applied. Read the current state before repeating a relative change. [Follow a task](agent-execution.md)

### Why does weather ask for a city?

Pikoo checks the current request, recent city mentions and an explicitly saved default. It does not infer your location. A forecast also requires synchronized time, Search and a usable source. [Configuration](configuration.md)

## Product and hardware

### Is the whole AI model running on ESP32?
No. ESP32 runs wake detection, conversation state, orchestration, tools and storage. Voice and reasoning models run at your configured endpoints. This is a device-owned Agent with cloud inference.

### Does Pikoo work without Internet?
USB can read local memory without service access. Voice, model reasoning and web search require their configured network services. Standby wake runs locally on DualEye and Audio Board.

### Do I need a separate Pikoo server?
No application server is required. Configure the voice and reasoning providers directly. Optional standard transport configuration is described in the configuration reference.

### Can I use any ESP32 board?
Start with a [supported profile](hardware-profiles.md) or add a board JSON using supported drivers. Check ESP32-S3, 16 MiB Flash, 8 MiB Octal PSRAM and native USB Serial/JTAG. Check the PCB revision before installing.

### Is an enclosure required? Can I use a different printer?
The electronics can be configured outside an enclosure. Printable parts and an offline illustrated guide are included. A different printer/material requires fit validation; printer profiles and a successful STL import do not prove mechanical fit.

### What belongs to the board profile or a plugin?

A profile describes peripheral wiring, shared buses and defaults. Reusing a controller with different pins typically needs profile changes. A new controller needs driver support in its plugin. All profiles run the same Agent. See [Architecture](architecture.md).

## Setup and services

### Which download should I choose?
Use the [board ZIP and matching installer](getting-started.md). Verify `source_commit` and `SHA256SUMS`. A standalone application BIN omits installation metadata. The [wake model](../models/hi-pikoo/README.md) is already present in the source tree.

### Where are the model files? Is Git LFS needed?
They are tracked under `models/hi-pikoo/`: `hi_pikoo.tflite` and `checkpoint.weights.h5`. Git LFS is not required. The checkpoint is for training; firmware uses the TFLite model with its matching policy.

### Can I use a chat-only provider for voice?
Not with the Live adapter. It requires client delegation, transcript events, PCM and Decisions. A compatible HTTP chat endpoint is sufficient only for the reasoning role when it implements function calling and tool-result messages.

### Can all services have different keys and providers?
Yes. Each service has its own endpoint, protocol, key and model fields. Credentials are not inherited across services. Changing a URL does not convert one protocol into another.

### Does passing configuration validation prove API access?
No. Validation is local. The provider must separately accept the model/key, implement the required protocol and be reachable from the board. A 401 usually concerns authentication; 429 concerns provider limits or quota.

### Is search mandatory? Can Pikoo read arbitrary URLs?
Providing a Responses search URL enables search. Existing Tavily configurations may additionally enable `read_webpage` through a same-origin extraction URL. Responses search exposes search results and citations, not arbitrary webpage extraction. Redirecting or authenticated pages are not guaranteed to work.

### How do I change English to Chinese?
Set `agent.language` to `zh-CN` and run `device.py configure`. The wake phrase stays “Hi, Pikoo”. `configure.py --language zh-CN` changes setup prompts; the configuration's language controls the device.

### Must I recompile when a key expires or Wi-Fi changes?
No. Update the complete private JSON and provision it over USB. Configuration is replaceable ordinary NVS. No eFuse operation is involved in normal setup or key rotation.

## Privacy, memory and controls

### Why does the screen say MIC OFF after a USB operation?
The transfer utility deliberately mutes the device before maintenance. Export leaves it muted. Run `device.py diagnose --port PORT --command unmute` when ready; do not reflash just to remove MIC OFF.

### Does idle audio leave the device?
DualEye and Audio Board perform standby wake locally. Active voice and task data are sent to the configured services. Explicit mute stops capture and the session.

### Are keys encrypted? Is a family export safe to publish?
The default configuration uses ordinary NVS without secure boot or Flash encryption. Physical Flash access may expose keys. A family export excludes credentials but includes list/memory/context content, so it is still private data.

### Does Pikoo learn everything it hears?
Automatic long-term memory learning is off. Explicit memory instructions control saved facts. Recent conversation is bounded context and differs from long-term memory. Pikoo does not infer separate speaker identities.

### How much can it save?
Shopping and todo each allow 32 entries. Memory supports up to 128 entries, up to 512 UTF-8 bytes each. Context has at most 24 fragments; the complete snapshot is bounded to 48 KiB. UTF-8 byte length is not character count.

### Why was a repeated action not applied twice—or why did it repeat?
Persisted call IDs prevent duplicate execution within the retained receipt window. Two separately generated requests can have different IDs even if their text is similar. Read back data before retrying after uncertain network outcomes.

### Does ending a conversation erase lists?
No. End clears short-term context, while lists and explicit memories remain stored. `forget` removes service configuration, not family data. Import replaces a snapshot; export first when retaining current data matters.

### Why is a plugin unavailable after switching it on?

Check `PIKOO_EXTENSIONS`. The build determines whether a plugin exists, the settings enable it, and driver state determines whether it can run. `extension <id> default` clears its USB override so the file setting or board default takes effect. See [Configuration](configuration.md#plugin-switch-precedence).

## Reliability, development and terms

### Does an eight-hour simulation prove eight-hour board stability?
No. Accelerated PCM replay checks software behavior under synthetic load. Board heap, Wi-Fi, I²S, AEC, power and thermal behavior need hardware measurements. Verification documents state the scope of each result.

### Can I test without microphones or sound?
Yes. Native tests use synthetic PCM and memory sinks. The offline eye preview renders states without provider calls or audio devices. See the development guide.

### Can the firmware package be used commercially?
Original source uses Apache-2.0. Wake weights and firmware containing them retain separate non-commercial model terms and third-party restrictions. Source licensing alone does not grant commercial model rights; consult the included terms for the intended distribution.

### How do I report a problem usefully?
Include firmware/version, board type, OS, operation, expected/actual behavior and redacted status/error codes. State whether it is a simulator or board result. Exclude configuration files, keys, recordings and family snapshots. Use private vulnerability reporting for security issues.

[Quick start](getting-started.md) · [Troubleshooting](troubleshooting.md) · [Security](../SECURITY.md)
