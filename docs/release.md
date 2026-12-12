# Verification and publishing

**English** | [简体中文](release.zh-CN.md) · [Documentation](README.md)

## Identify a build of Agent 3.0

Use [successful main runs](https://github.com/skiyo/pikoo/actions/workflows/checks.yml?query=branch%3Amain) for current bench artifacts. Select the board, verify the inner checksums, and match the installer to `source_commit`. Look for `agent_version: 3` in `PIKOO_EXTENSIONS` after installation. The default firmware version `2.0.0` alone is ambiguous. [Installation](getting-started.md) · [Migration](migration.md)

| Evidence for [`0fba0a7`](https://github.com/skiyo/pikoo/commit/0fba0a7589c5d2ece9b04ffcd4544b0a63179c6e) · 2026-12-12 | Scope |
|---|---|
| [Software checks](https://github.com/skiyo/pikoo/actions/runs/48927777609) | Host suite and three ESP-IDF builds passed, including upgrade preflight and bench packaging. |
| [Agent fixtures](../firmware/tests/agent_v3_test.cpp) | 400 bilingual policy checks with supplied arguments, plus storage, cancellation and weather tests. No model accuracy score. |
| [Public audit](https://github.com/skiyo/pikoo/actions/runs/48927777590) | Repository checks passed. Hardware, real voice and live services require separate evidence for that image. |

## Read evidence by environment

[verification.json](verification.json) and [Body control acceptance](body-verification.md) are historical records. They preserve measured workloads, image identity, units and limitations. Read the record for the tested image. Use `source_commit`, the firmware label or SHA256, and the plugin list when associating a result with an artifact.

| Evidence | Verify | Record |
|---|---|---|
| Native software tests | Sessions, tools, cancellation, config and queues | Source commit, test command and outcome |
| Mock services over local TLS | Protocol, credentials, HTTP and reconnect behavior | Fixture protocol and cycle count. Production services have separate acceptance |
| Accelerated PCM | Bounded synthetic audio and backend work | Simulated duration and workload. Board run time uses the actual measured elapsed time |
| ESP-IDF builds and packages | Compilation, partition fit and artifact integrity | Source commit, board, included plugins and manifest |
| Offline hardware | Physical input/output, USB, onboard memory and applicable peripherals | PCB revision, firmware label or digest, plugin options and measured operations |
| Real services and acoustic checks | Provider behavior and actual voice/interaction on the tested board | Service protocol, test board/image, duration and limits |

### Hardware and build records

| Evidence record | Target and identity | Result and scope |
|---|---|---|
| 2026-12-12 silent [candidate wake test](../models/hi-pikoo-20261211/MODEL_CARD.md) | Audio Board v1.1 with opt-in weights `ec3cb64b`, instrumented app SHA256 `b56ed5e559c0e5c08951799e3515981616182b10de892715fc46a901732ba6f0` | Direct detector input yielded 4/4 synthetic hits and 0/3 near misses triggered. All 7,900 vector dot products matched scalar checks. A separate USB wake with the amp disabled and all-zero upstream audio completed one real Live greeting, chat, idle farewell and standby cycle. Earlier trials saw a connection timeout and dropped sessions. Human acoustic wake, audible quality and endurance remain unverified |
| [Historical engineering record](verification.json) and [body-control record](body-verification.md) | DualEye revision and measured image digests in the records | Historical voice, memory, search, body actions and fault outcomes apply to the named images. Partial voice batches and synthetic loads remain identified there |
| [Audio Board SDK bench](https://github.com/skiyo/pikoo/pull/4) | Audio Board v1.1, SDK revision in PR #4, headless image labelled `2.0.0-sdk1-bench` with display and touch omitted | Physical USB tests passed for gain adjustments, duplicate calls, disabled-volume rejection, configuration precedence, reboot readback and microSD mount/unmount/remount. Standby capture and upload counters stayed at zero. Screen, touch and real Live/LLM/Search integration remain pending |
| [Firmware layout build](https://github.com/skiyo/pikoo/actions/runs/47636943942) | Directory reorganization at [`5387221`](https://github.com/skiyo/pikoo/commit/5387221983c4a954e899c9989e1a03ffe2958a23), all three default profiles | GitHub software checks and profile builds passed. The earlier offline hardware evidence belongs to the headless SDK image above |
| [Shared ESP32-S3 refactor](https://github.com/skiyo/pikoo/actions/runs/48207854415) | Main commit [`1701f4b`](https://github.com/skiyo/pikoo/commit/1701f4b9586c554d2e6e4b06f038189d09520266), all three default profiles | Host and simulator passed, and all three builds passed preflight and packaging. The GPIO shutter fixture covered ringback, microphone gating, standby and fake-camera readiness. Hardware acceptance is pending for these images |
| [2.0.0 notes](releases/2.0.0.md) | Historical DualEye description | Match any archived image to its own manifest. |
| [2.1.0-rc.1 notes](releases/2.1.0-rc.1.md) | Audio Board camera prerelease | Its K2 shutter belongs to that build. For Agent 3.0 use [K1 controls](camera.md). |

Record natural household wake behavior, listening quality, final-enclosure AEC, physical power-cut recovery and long-duration operation as separate acceptance runs. See the commit-specific [Software checks](https://github.com/skiyo/pikoo/actions/workflows/checks.yml) for later builds.

## Bench artifacts from Software checks

The firmware matrix builds all three profiles. For each profile, `tools/package-target.py` packages images, install metadata, notices, the source commit, board/extension list and SHA256SUMS. These appear as per-run Actions artifacts. The manifest marks hardware verification as pending. Use the manifest’s source commit to select the repository checkout for the installer. When wake is enabled, the packager verifies that the application embeds the approved Hi Pikoo model and frozen policy. The archive records both hashes and includes the model terms and attribution.

```sh
python tools/package-target.py --board waveshare-audio-v1.1 --build firmware/build-audio --output dist
```

### Main build artifacts

> **Historical checksums only.** This build predates Agent 3.0. Use the current workflow above to choose an image for installation.

These SHA256 values identify `pikoo.bin` inside each ZIP. Use `SHA256SUMS` to verify the complete package and `release-manifest.json` to identify its source. All three artifacts show `source_commit` `1701f4b9586c554d2e6e4b06f038189d09520266`. If a download expires, build the profile from that source revision.

| Bench ZIP | Application SHA256 | Hardware acceptance |
|---|---|---|
| `esp32s3-core` | `d63ecd8555a11f1cbbcd5a02c5336bdfa1d08c433c20b917b7fd57f2eb900ada` | Pending |
| `waveshare-dualeye-1.28` | `5f2234cbb04812cb2c0b49e9dcedfdd31cb73b0ec5c273fc0ec0e1e6a902e895` | Pending |
| `waveshare-audio-v1.1` | `5102777c998b47d65e470fcb2cae1b6fc386ba0b106c2f4055bc67e388420140` | Pending |

## Prepare the public DualEye Release

1. Check version agreement between `VERSION`, the firmware build and `release-plan.json`.
2. Validate public examples and run the documented software/network checks.
3. Build the exact target with ESP-IDF 5.5.5 and the reviewed model/policy pair.
4. Confirm partition fit, image identity, dependency notices and model publication metadata.
5. Validate board changes with an explicit workload. Preserve existing private data and record test limitations.
6. Package and verify all archive entries and checksums. Exclude NVS, keys, recordings and family snapshots.

```sh
python tools/package-release.py --build firmware/build-dualeye \
  --model models/hi-pikoo/hi_pikoo.tflite \
  --checkpoint models/hi-pikoo/checkpoint.weights.h5 \
  --idf "$IDF_PATH" --output /absolute/output/pikoo-release
```

Use a new output directory. This command creates the firmware/model ZIPs, manifest and checksums; it does not publish or access USB. The model publication check verifies a hash-bound permission record and retains non-commercial terms.

## Automated publication

The `Publish release` workflow runs from main through manual dispatch or a release-plan/workflow change. It waits for software and public checks on the exact commit, cross-builds the DualEye firmware, packages assets and adds the application-only BIN. The publisher checks that main still points to that commit, uploads into a draft, verifies returned size/SHA256, then makes the release public.

An already published release is preserved. Branch cleanup is optional in `release-plan.json` and limited to unprotected `codex/` branches whose tips are ancestors of the checked commit, with a final ref check. Main, archive branches and unmerged work are retained. Ordinary documentation edits do not trigger a new binary release.

## Asset contract

| Asset | Contents |
|---|---|
| Firmware ZIP | Source, USB installer, matching images and dependency notices |
| Model ZIP | TFLite, checkpoint, policy, metadata, attribution and terms |
| Application BIN | Application partition only; use the installer for normal updates |
| `release-manifest.json` | Source/version, board and extensions, model/policy and firmware hashes |
| `SHA256SUMS` | Download integrity checks |

Consumers should start with the [quick start](getting-started.md); maintainers should preserve validation scope rather than converting limited tests into universal reliability claims.
