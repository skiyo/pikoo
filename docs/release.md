# Build, verification and distribution

**English** | [简体中文](release.zh-CN.md) · [Documentation](README.md)

**[3.0 RC 2](https://github.com/skiyo/pikoo/releases/tag/v3.0.0-rc.2)** · [Precompiled Audio Board installation](quick-install.md) · [Backups and recovery](firmware.md)

[VERSION](../VERSION) sets `3.0.0-rc.2`. Build and install from the same commit. This release candidate uses Agent 3.0, device configuration v1, plugin SDK v1 and Flash SQLite schema v4. Use family `restore` for native backups. Legacy v2 snapshots support migration and limited interchange.

**Keep layout migration in preflight until physical acceptance.** Record [software tests](development.md), three application sizes, [readback and power-loss results](development.md#storage-acceptance-on-a-spare-board) and [session and peripheral evidence](stability.md) separately. Keep the prerelease label while physical results are pending. Check [distribution rights](public-audit.md) before publishing.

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
| `waveshare-audio-v1.1` | Two builds at −6 dB, with and without Hi Pikoo | Public ZIP only for `--no-wake` K1 video |

For Core, choose a successful [main workflow](https://github.com/skiyo/pikoo/actions/workflows/checks.yml?query=branch%3Amain), extract the artifact and inner ZIP and run `shasum -a 256 -c SHA256SUMS` inside. Match `release-manifest.json` → `source_commit` to the installer checkout and `board` to the hardware. The manifest identifies a CI build. Firmware publication requires separate review. [Weight permission](../models/hi-pikoo/PERMISSION.md) · [Dependencies](../THIRD_PARTY.md)

### Rebuild the public Audio Board ZIP

Use an unmodified checkout of the release tag and a fresh build directory. This is a separate build without detector code or weights. It keeps speech, video and the physical controls. A normal build with a disabled wake setting still embeds the model and must stay out of the public ZIP.

```sh
BOARD=waveshare-audio-v1.1
BUILD="$PWD/firmware/build-rc"
PIKOO_BUILD_DIR="$BUILD" bash tools/build-device.sh --board "$BOARD" --no-wake
python tools/wake_distribution.py --board "$BOARD" --build "$BUILD" --no-wake
python tools/package-target.py --board "$BOARD" --build "$BUILD" --no-wake --output dist
python tools/check-package.py "dist/pikoo-$BOARD-$(cat VERSION).zip"
```

Verify the app descriptor, matched dependency lock, hardware profile, allowed flash offsets, empty speech-model table, notices and internal file hashes. Copy only the validated ZIP to a release. The release-level `SHA256SUMS` covers the downloadable archives. GitHub's automatically generated source archives are separate.

### Camera and voice evidence

For an Audio Board candidate, record the flashed firmware commit and binary hash independently of documentation revisions. Keep [host fixtures](development.md#silent-camera-and-voice-checks), three board build results and [same-board measurements](stability.md) separate. Compare first frame, median display rate, voice continuity, speech latency, K2 photo receipts and memory headroom. Record local display, media submission and remote receipt separately. Leave unmeasured cases pending. Share redacted counters only.

## Validation scope

- [Software tests](development.md) exercise 400 bilingual policy cases, mock services, 100 local network cycles and accelerated PCM. They measure software behavior under controlled inputs.
- [Host model checks](../training/README.md) inspect INT8 operators and replay features. The [model card](../models/hi-pikoo/MODEL_CARD.md) identifies the evaluated samples and limitations.
- Record board revision, source commit, image hash, memory headroom, wake timing where supported, playback, K1 video and K2 storage and long-run stability on physical hardware. Verify real providers separately with authorized credentials and non-sensitive inputs. Mark each untested combination pending.

<a id="media-changes"></a>

## What changed in this candidate

- **Picture sharing.** K1 still starts and ends the call. The [sampler](parallel-vision.md#frame-selection) skips redundant H.264 work and refreshes a still scene. K2 saves the picture shown locally. K3 browses it after the call.
- **Sound.** The receive queue holds bounded PCMU packets in PSRAM. The playback format, selected voice, volume, opening behavior and 20-second idle policy are unchanged. The HTTP request objects are released before the media handshake.
- **Diagnostics.** [USB timing and usage](usb.md#live-receipts) distinguishes a service duration from the time spent connecting. A session can close without a final usage value.
- **Upgrade.** Existing layout 2 devices can follow the [application upgrade](quick-install.md) after a private backup. No new proxy, media account, SDK, partition table, database migration or device configuration is needed for this change.

[Silent checks](stability.md#sample-check) cover synthetic video and transport. Check the release assets for results on the tagged binary. The standard test suite does not certify child speech, live acoustics, camera movement or long-term battery operation.
