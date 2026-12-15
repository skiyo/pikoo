# Build, verification and distribution

**English** | [简体中文](release.zh-CN.md) · [Documentation](README.md)

[VERSION](../VERSION) sets `3.0.0-dev`. Build and install from the same commit. The development build uses Agent 3.0, device configuration v1, plugin SDK v1 and Flash SQLite schema v3. Use family `restore` for native backups. Legacy v2 snapshots support migration and limited interchange.

**Keep layout migration in preflight until physical acceptance.** Record [software tests](development.md), three application sizes, [readback and power-loss results](development.md#storage-acceptance-on-a-spare-board) and [session and peripheral evidence](stability.md) separately. Keep development status while device results are missing. Check [distribution rights](public-audit.md) before publishing.

## Check a build

Activate ESP-IDF 5.5.5. From the repository root choose a [profile and matching build directory](hardware-profiles.md). This example checks the round board without accessing USB.

```sh
BOARD=waveshare-audio-v1.1
BUILD=firmware/build-audio
git rev-parse HEAD
bash tools/build-device.sh --board "$BOARD"
python tools/wake_distribution.py --board "$BOARD" --build "$BUILD"
python tools/device.py upgrade --port /dev/unused --board "$BOARD" --build "$BUILD" --dry-run
```

Each default build starts from its [board lockfile](../firmware/boards). The verifier checks the component set, versions, hashes and target recorded in the build’s `pikoo-dependencies.lock`. Custom feature selections may resolve different components.

Check the board, firmware version, application hash and free space in the 6 MiB factory partition. On voice boards also check embedded model bytes, both SHA256 strings and the default gain in the volume Skill. Stop if any check fails. Use [Quick start](getting-started.md) for first installation.

## Distribution rules

The source tree contains [Agent Core](../firmware/core/README.md), [hardware plugins and Skills](../firmware/plugins/README.md), examples and the [non-commercial detector](../models/hi-pikoo/LICENSE.md). The board profile determines what is embedded in a binary. Choose a delivery path by checking its contents.

| Target | CI checks | Public output |
|---|---|---|
| `esp32s3-core` | Default build, image layout, no wake model | Core ZIP with metadata, checksums and notices |
| `waveshare-dualeye-1.28` | Default build, layout, Hi Pikoo, −24 dB | Source and weights only |
| `waveshare-audio-v1.1` | Default build, layout, Hi Pikoo, −6 dB | Source and weights only |

For Core, choose a successful [main workflow](https://github.com/skiyo/pikoo/actions/workflows/checks.yml?query=branch%3Amain), extract the artifact and inner ZIP and run `shasum -a 256 -c SHA256SUMS` inside. Match `release-manifest.json` → `source_commit` to the installer checkout and `board` to the hardware. The manifest identifies a CI build. Firmware publication requires separate review. [Weight permission](../models/hi-pikoo/PERMISSION.md) · [Dependencies](../THIRD_PARTY.md)

### Camera and voice evidence

For an Audio Board candidate, record the flashed firmware commit and binary hash independently of documentation revisions. Keep [host fixtures](development.md#silent-camera-and-voice-checks), three board build results and [same-board measurements](stability.md) separate. Compare first frame, median display rate, voice continuity, image and speech latency, and memory headroom with the reference. Record whether Live was reused or prepared. Leave unmeasured cases pending. Share redacted counters only.

## Validation scope

- [Software tests](development.md) exercise 400 bilingual policy cases, mock services, 100 local network cycles and accelerated PCM. They measure software behavior under controlled inputs.
- [Host model checks](../training/README.md) inspect INT8 operators and replay features. The [model card](../models/hi-pikoo/MODEL_CARD.md) identifies the evaluated samples and limitations.
- Record board revision, source commit, image hash, memory headroom, wake timing, playback, camera confirmation and long-run stability on physical hardware. Verify real providers separately with authorized credentials and non-sensitive inputs. Mark each untested combination pending.
