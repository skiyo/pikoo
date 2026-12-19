# Development and testing

**English** | [简体中文](development.zh-CN.md) · [Documentation](README.md)

## Choose a development task

Choose a visible outcome first. To make a second pair of eyes blink, follow the display driver and the board profile. To change when the model *offers* a blink, inspect the [eyes Skill](../firmware/plugins/eyes/SKILL.md), [body schema](../firmware/plugins/body/plugin.hpp) and [policy](../firmware/core/include/pikoo_policy.hpp). To change how a task is queued or cancelled, start in [Agent Core](../firmware/core/README.md).

| Goal | Implementation path | Test first |
|---|---|---|
| Change wiring | [Profile JSON](hardware-profiles.md) → resolver → generated board definitions | Resolve a real and a simulated profile below |
| Add a fast tool | [Volume plugin](../firmware/plugins/volume/plugin.hpp) → [turn policy](../firmware/core/include/pikoo_policy.hpp) → executor | `bash tools/test-body.sh` |
| Wait for hardware | [Camera registration](../firmware/plugins/camera/plugin.hpp) → [async SDK](plugin-sdk.md) → interaction state | Both body and core tests, including cancellation |
| Add a service adapter | [Configuration](configuration.md) → [request and result handling](../firmware/core/pikoo_backend.cpp) | Simulated service and network suites |

## Set up the right environment

Firmware builds require ESP-IDF 5.5.5 and the ESP32-S3 toolchain. Host tests use C++17, Python 3, and the OpenSSL and SQLite development libraries. Activate ESP-IDF so `IDF_PATH` points to the checkout with cJSON. The enclosure guide uses the built-in Node.js 24+ test runner with no additional JavaScript dependencies.

On macOS, set `OPENSSL_PREFIX` to the OpenSSL installation prefix if needed. On Ubuntu, install `libssl-dev` and `libsqlite3-dev`. Training dependencies are separate. Ordinary development requires no TensorFlow installation or service key.

## Repository map

| Directory | Change here when… |
|---|---|
| `firmware/core` | Adding configuration, protocol normalization, session/tool behavior |
| `firmware/plugins` | Capability interfaces, chip and bus drivers, and interaction presets |
| `firmware/boards` | Board JSON for wiring, instances, interaction and startup defaults |
| `firmware/platform/esp32` | ESP-IDF boot, tasks, USB, transport, storage and shared buses |
| `sdk/plugin` | Public C++ plugin contracts and registration API |
| `firmware/simulator` | Native test drivers, Agent and shutter regression, eye rendering tests |
| `tools` | Changing installation, provisioning, packaging or checks |
| `examples` | Configuration template and [runnable plugins](../examples/README.md) |
| `models/hi-pikoo` | Updating a reviewed model/policy and its metadata |
| `training` | Working on corpus validation, training or model evaluation |
| `hardware/enclosure` | Editing printable parts and bilingual assembly instructions |

## Run silent software checks

```sh
bash tools/check.sh
PIKOO_SANITIZE=1 bash tools/test-local-agent.sh --services
bash tools/test-local-agent.sh --network --cycles 100
bash tools/test-local-agent.sh 28800
```

`check.sh` covers publication/link checks, native body control/inference retry/audio/session/eyes, snapshot export and enclosure guide tests, generation planners, sanitized service tests and Python tooling. The explicit service command is useful during focused development; it need not be repeated after an unchanged passing full suite. Network fixtures use fake credentials and local TLS services. The last command accelerates 28,800 seconds of synthetic PCM; it is not eight hours of real elapsed-time board operation. These tests do not open microphones or speakers.

Follow the [DualEye guide](dualeye.md#run-the-preview) to render a frame offline. After a renderer change, run `python3 tools/render-eyes.py` with Pillow installed to regenerate the reference images in `docs/images/dualeye`. Review the image changes before committing.

### Silent camera and voice checks

For a focused change, choose the relevant commands below. The full suite above includes them. These fixtures use simulated time, synthetic bytes and local test transports. No board, audio device, service key or real image is required.

```sh
bash tools/test-body.sh
bash tools/test-body-http.sh
bash tools/test-core.sh
python3 -m unittest discover -s tools -p 'test_stability.py'
```

| Evidence | What it checks |
|---|---|
| [Session controllers](../firmware/tests/parallel_vision_test.cpp) | Two simulated 30-minute holds, 100 shots on an existing call, 100 cancelled requests with late replies, both response orders, consent and hangup |
| [HTTP transport](../firmware/tests/body_http_test.cpp) | Concurrent reasoning and maximum-size synthetic JPEG requests over 100 iterations, including 50 cancellations |
| Core and [audit tests](../tools/test_stability.py) | Button and display behavior, sample validation, counter changes and rejected traces |

These tests cannot measure frame rate, dual TLS memory demand on a board, audible gaps or provider latency. Record those separately in the [same-board procedure](stability.md).

### Inspect the screen offline

The optional [screen simulator](../firmware/simulator/photo-screen.cpp) uses synthetic pictures and the firmware RGB565 renderer. With Cairo and pkg-config installed, run these commands from the repository root. Inspect the twelve views for layout and color. Touch orientation, frame rate and current still require a physical device.

```sh
c++ -std=c++17 -O2 -Ifirmware/plugins/display firmware/simulator/photo-screen.cpp \
  $(pkg-config --cflags --libs cairo) -o /tmp/pikoo-screen
/tmp/pikoo-screen /tmp/pikoo-screens.png
/tmp/pikoo-screen /tmp/pikoo-progress.png --progress
```

## Targeted checks and real speech

`bash tools/test-body.sh` runs both the body controller and [Agent 3.0 tests](../firmware/tests/agent_v3_test.cpp). The 400 cases supply arguments for 25 intents × 2 languages × 8 forms. They exercise policy decisions. The same binary tests snapshot conversion, full storage, ordered task cancellation and missing weather sources. Model tool selection, speech recognition and hardware actions need independent evidence.

Select the smallest relevant checks for a change and retain passing, unaffected evidence. Use `bash tools/test-body.sh` for body control, `bash tools/test-body-http.sh` for inference retry, and `bash tools/test-eyes.sh` for mounted direction/rendering. Do not repeat the same subset after an unchanged passing full suite. Broaden regression only when changed code or a new failure justifies it.

Real-speech tests play through Mac speakers and call configured services. Run them only when audible testing is explicitly allowed; silent checks never start them:

```sh
python tools/generate-body-voice.py --cases testdata/body_voice_cases.json --out /tmp/pikoo-voice-fixtures
python tools/test-body-voice.py --port PORT --cases testdata/body_voice_cases.json --audio-dir /tmp/pikoo-voice-fixtures --out /absolute/private/voice-results.json
```

Tingting and Samantha voices, unmuted system output and clear microphone pickup are required. Verification checks actual results, write counts and receipts. Negative/quoted cases additionally require decision evidence and no unintended session closure. Normal batches retain the session; opt-in `--snapshot-every N` separately stresses mute/export/unmute reconnection and defaults off. Keep episode notes and test data private. Verify that native backups omit transcripts and legacy exports have empty `history`.

Compound fixtures are in `testdata/body_voice_compound_cases.json`. For a focused change, create a private fixture file containing only affected cases, generate its matching speech files, then run it. For optional model checks, build the local executor with `bash tools/build-body-host.sh`. The next command sends synthetic requests to the paid reasoning service. `python3 tools/test-body-semantics.py --config /absolute/private/device.json --out /absolute/private/semantic-results.json` checks tool selection through the shared C++ executor without operating hardware. It does not establish real microphone, acoustic or endurance acceptance. See [verification and publishing](release.md) for evidence scope and records.

## Extend an adapter or tool

Place service protocol adapters in `firmware/core/` and keep transport and storage integration in the ESP32 platform. Align the C++ and Python configuration validators for a protocol change. Test authentication, parameter limits, cancellation, errors and persistence through mock services. See [Architecture](architecture.md) and [Configuration](configuration.md).

For a new inference protocol, update both [Python](../tools/configure.py) and [firmware](../firmware/core/pikoo_config.cpp) validation. Preserve call IDs when mapping the provider response, send results back in the same protocol and enforce [task budgets](agent-execution.md). Test a successful read, malformed arguments, expired tokens and a provider failure after a committed write. Keep credentials out of fixtures.

## Add or change a board profile

1. Check the ESP32-S3 Flash, octal PSRAM, native USB, PCB revision, controllers and pin assignments. Equivalent hardware and wiring can reuse an existing profile.
2. Add a JSON file under `firmware/boards/` with device instances, wiring, shared buses, logical roles and extension defaults. Run `python3 tools/hardware_profiles.py --board <id>` to validate the wiring and dependencies. Register any new controller driver before selecting it in the profile.
3. Build the profile, validate the artifact manifest and USB offline memory, then record evidence for each peripheral or service exercised. See [Board profiles](hardware-profiles.md).

### Add or change a plugin

Keep the implementation and driver under the relevant capability in `firmware/plugins/`. Use public C++ interfaces from `sdk/plugin/`. Register device-side requirements and follow the [Plugin SDK](plugin-sdk.md) for model tools, Skill, argument validation and receipts. Test omitted, disabled and ready cases for optional features, plus a tool becoming disabled before dispatch and failed executions.

### Simulate a profile and shutter

Run from the source root:

```sh
python3 tools/hardware_profiles.py --board waveshare-audio-v1.1
python3 tools/hardware_profiles.py --simulate --profiles firmware/simulator/profiles --board simulator-gpio-shutter
bash tools/test-core.sh
```

The real Audio Board profile and [simulated profile](../firmware/simulator/profiles/simulator-gpio-shutter.json) run through the same C++ state machine. The fixture uses GPIO4 as the shutter, the seven-pixel WS2812 layout on GPIO38, and a fake OV5640 for registration and readiness checks. Each profile prints `PASS: … shutter, ringback, greeting gate, inactivity and camera readiness`. Tests cover zero microphone upload during ringback and greeting, the 20-second setup deadline and 20-second idle timeout, capture replacement, single confirmation and stale result rejection. Run `tools/test-body.sh` to check the vision request, response and device-memory boundary. The [parallel vision fixture](../firmware/tests/parallel_vision_test.cpp) runs the session controllers with a virtual clock and simulated I/O. Use `tools/test-body-http.sh` for concurrent transports and `tools/test-eyes.sh` for eye rendering.

For a new board, copy a shipped profile, set a unique `id` and `build_name`, verify pins, buses, addresses and roles, then run `python3 tools/hardware_profiles.py --board <id>` and `bash tools/build-device.sh --board <id>`. Select supported chip instances in production and keep the OV5640 fixture in the simulator profile. Pass both `--board` and `--build` for an installer preflight.

## Validate firmware changes

Build the affected [profiles](hardware-profiles.md) using `tools/build-device.sh`. The Software checks workflow cross-builds core-only, DualEye and Audio Board. Build locally for the same target and record image size, partition fit and static memory. On the board measure heap low water, largest free block, stack margin, queue peaks and I²S errors under concurrent voice/backend work. Test restart readback and cancellation with disposable data. Acoustic tests, power-cut tests and long-duration runs require explicit hardware evidence; report duration and workload, not only “passed”.

Use a fresh build directory for the Audio Board memory check. A cached `sdkconfig` retains previous sensor options. Verify that only OV5640 is enabled and check the JPEG conversion scratch and attention lookup table in `pikoo.map`. The [linker fragment](../firmware/platform/esp32/main/round_memory.lf) places only those two library objects' BSS in PSRAM. Audio and Flash stacks and LCD DMA stay internal. The SD worker prefers PSRAM and delegates mount-time NVS access to the Flash worker. It uses an internal stack if the Flash worker is unavailable or external stack allocation fails.

Measure local preview, preview during speech, repeated opens and retakes after analysis separately. Divide completed display updates by time in matching preview windows. Report sensor recovery separately. Compare current samples and the since-boot low watermark in `heap status`. Record recent session loop P99 from `perf status` and check `audio stats` for supply gaps and decoder, queue and I²S errors. Preserve the 900 ms speech prefill when tuning preview throughput.

To include training tests, [prepare the training environment](../training/README.md), then run `PIKOO_CHECK_TRAINING=1 bash tools/check.sh` with that Python interpreter. Check for skips. Downloading corpora or generating paid audio requires a separate workflow.

[Architecture](architecture.md) · [Build verification](release.md) · [Contributing](../CONTRIBUTING.md)

## Storage acceptance on a spare board

**Hold general migration until the spare-board checks below pass.** With ESP-IDF 5.5.5, FatFS and 512-byte safe-mode sectors, six simulated layouts each had one mismatched page on unaligned reads. On an ESP32-S3 Audio Board v1.1, 3 of 27 cross-page reads during database startup differed from page-bounded reads. All three began at logical sector 165. The database passed its integrity check with page-bounded reads.

The [Flash adapter](../firmware/platform/esp32/main/flash_memory.cpp) now splits reads and writes at each 4 KiB wear-levelling page boundary, including the first mount and journal recovery. [Host tests](../tools/test-storage.sh) cover a discontinuous page mapping, boundary lengths and I/O errors. Physical power-loss and long-run tests are still required.

1. Record board, build revision, partition map, filesystem settings and alignment. With synthetic bytes compare sequential and unaligned reads spanning one or more pages against the source. Repeat after remount and reboot. Preserve offsets and checksums on any mismatch.
2. Exercise real transactions, search, update, forget, backup and restore. Compare IDs, revisions, counts and payloads with an independent commit log. Interrupt 100 writes at randomized points on expendable hardware. Require the last acknowledged changes to survive and transactions to remain atomic. Stop on any discrepancy.
3. With the same query set report cold and warm p50/p95/p99 read times at the current 32 KiB cache target. Measure free heap, audio drops and task progress during saves and card removal. Larger caches, PSRAM search text and compression remain experiments. Keep the baseline unchanged for comparison.
4. Attach the [physical matrix](stability.md), a private backup verification result and [migration preflight](storage.md). Run the complete [file workflow](files.md) with no card, a full card and a changed card. Use synthetic content to check that capture alone creates no file, either confirmation sends one image and only successful recognition triggers automatic saving.
