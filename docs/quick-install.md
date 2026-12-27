# Pikoo 3.0 RC 2 · Audio Board installation

**English** · [简体中文](quick-install.zh-CN.md) · [Documentation](README.md)

**For testers with a Waveshare ESP32-S3-AUDIO-Board v1.1, 16 MiB Flash and 8 MiB octal PSRAM.** This candidate needs physical acceptance. Use a spare board first. For DualEye and Core, [build from source](getting-started.md).

The [RC 2 release](https://github.com/skiyo/pikoo/releases/tag/v3.0.0-rc.2) includes a ready-to-flash ZIP, source and the [R6.1 enclosure](../hardware/audio-board-enclosure/README.md). The round-board ZIP includes the K1 video application and USB tools. It contains no Wi-Fi credentials, service keys, family data or Hi Pikoo detector. [Third-party notices](../THIRD_PARTY.md)

## 1. Check the download

Download `pikoo-waveshare-audio-v1.1-3.0.0-rc.2.zip` and `SHA256SUMS` into a new directory. Use a macOS or Linux terminal there. Compare the first line to the published digest and stop on any failure. On Linux, `sha256sum` can replace `shasum -a 256`.

```sh
ZIP=pikoo-waveshare-audio-v1.1-3.0.0-rc.2.zip
grep -F "  $ZIP" SHA256SUMS | shasum -a 256 -c -
unzip "$ZIP" -d pikoo-rc2
cd pikoo-rc2
shasum -a 256 -c SHA256SUMS
```

All remaining commands run in this extracted directory. Install Python 3.11 first. Pip downloads the USB dependencies. The application is already compiled.

```sh
python3.11 -m venv .venv
. .venv/bin/activate
python -m pip install -r requirements.txt
BOARD=waveshare-audio-v1.1
python tools/device.py upgrade --port /dev/unused --board "$BOARD" --build . --dry-run
```

A dry run checks local files only. It cannot identify a connected board, check a service account or verify a network route.

## 2. Back up before writing

With power disconnected, check the [board and cables](hardware.md). For video use the OV5640 and a recognized rear JD9853 module. Connect a USB data cable, close every serial monitor and find the board port. Substitute its actual name for `PORT` everywhere below.

```sh
python -m serial.tools.list_ports
umask 077
PRIVATE="$HOME/.config/pikoo/rc2-$(date +%Y%m%d-%H%M%S)"
mkdir -p "$PRIVATE"
```

On an **existing Pikoo**, export the family database in muted standby using the matching installed version's tools. Copy the microSD contents separately. Older firmware may be unable to read SQLite schema v4. If export or verification fails, stop. A backup can contain private keys, network names, family memories and previously deleted material. Never publish it.

For both first installation and upgrade, the following operation reboots the board, reads all 16 MiB and verifies the backup. Use a new private directory for each device.

```sh
python tools/device.py backup --port PORT --board "$BOARD" --backup "$PRIVATE/flash"
```

## 3. Choose exactly one path

### A. Existing Pikoo with layout 2

This writes only the application. Use it on the same board with compatible data and partitions. The tool checks the running board ID and partition table. Leave your existing configuration in place. A failed check is a reason to stop and investigate.

```sh
python tools/device.py upgrade --port PORT --board "$BOARD" --build .
```

### B. New board

First confirm the exact board revision. Installation replaces bootloader, partition table, application and speech model table. It requires a verified backup identical to the connected chip. A missing partition table is accepted only for a fully erased chip. Never erase a board to bypass an error. Keep the cable connected until the tool reports successful verification.

```sh
python tools/device.py install --port PORT --board "$BOARD" --build . --backup "$PRIVATE/flash" --dry-run
python tools/device.py install --port PORT --board "$BOARD" --build . --backup "$PRIVATE/flash"
```

### C. Old layout or unknown history

Stop before writing. For a known Pikoo layout 1, only run the offline preflight below. Keep the original backup and read [migration and recovery](storage.md). Physical migration tests are pending. A full-device restore overwrites everything on Flash, including newer data.

```sh
python tools/device.py migrate-layout --port PORT --board "$BOARD" --build . --backup "$PRIVATE/migration" --dry-run
```

## 4. Configure a new installation

Copy the [video example](../examples/device.video.example.json) once. Edit only your private copy. Use your own 2.4 GHz Wi-Fi, Live credential with access to `gpt-live-1.2` and a compatible HTTPS CONNECT proxy for the media connection. The example proxy is a placeholder. This firmware selects the video path with the configured OpenAI Live URL and model. The voice example is `marin`. For separate reasoning and search, see [service configuration](configuration.md). These are third-party services with their own terms and costs.

```sh
cp -n examples/device.video.example.json "$PRIVATE/device.json"
```

After editing, validate first. **The second command replaces the complete device configuration and reboots.** Skip it on an upgrade unless your private file includes all settings you want to retain.

```sh
python tools/device.py configure --port PORT --board "$BOARD" --config "$PRIVATE/device.json" --dry-run
python tools/device.py configure --port PORT --board "$BOARD" --config "$PRIVATE/device.json"
```

## 5. Verify locally, then try a call

Check the port again after reboot. Expect dark standby and `waveshare-audio-v1.1`. Verify storage before relying on memories.

```sh
python tools/device.py diagnose --port PORT --board "$BOARD" --command status
python tools/device.py diagnose --port PORT --board "$BOARD" --command "memory status"
```

**Before holding K1**, point the camera at a non-sensitive object and let people nearby know. A video call sends sound and sampled frames to Live and may cost money. There is no per-frame approval. The sender checks a 128 × 96 view about once a second at normal load. It skips some unchanged views and periodically sends a fresh H.264 image. A moving display alone cannot confirm that Live has received an image.

- Hold K1 for one second to call. Speak after the connected tone. After about 1.5 seconds of quiet, Pikoo requests a short hello. Hold K1 again to end. Around 20 seconds of inactivity triggers a goodbye.
- During video, tap K2 for a local JPEG on [enabled, authorized microSD](files.md). No separate JPEG upload or automatic photo collection. Holding K2 has no effect.
- In standby, tap K3 to browse locally. On a confirmation page wait 600 ms and make a fresh tap on K1. A dim page wakes on the first action.

For failures, save redacted counters from [diagnostics](troubleshooting.md). See [privacy controls](../SECURITY.md), [board operation](audio-board.md) and [release checks](release.md) before using this candidate with a family.
