# Quick start

**English** | [简体中文](getting-started.zh-CN.md)

## 1. Select the target

| Hardware | `--board` value | Default source-build directory |
|---|---|---|
| Non-touch Waveshare DualEye 1.28 | `waveshare-dualeye-1.28` | `firmware/build-dualeye` |
| Waveshare Audio Board v1.1 | `waveshare-audio-v1.1` | `firmware/build-audio` |
| ESP32-S3 with native USB and no required peripherals | `esp32s3-core` | `firmware/build-core` |

Use 16 MiB Flash, 8 MiB octal PSRAM, stable USB power and a data cable. Check physical model, PCB revision, speaker and display connections first. Audio Board and core-only packages are for bench validation. [Board profiles](hardware-profiles.md) · [Hardware](hardware.md)

## 2. Obtain matching firmware and installer

Build this revision with ESP-IDF 5.5.5 using the commands in [Board profiles](hardware-profiles.md), or download the corresponding Core/Audio Board bench ZIP from the Software checks Actions run. Extract the ZIP, verify its files using `shasum -a 256 -c SHA256SUMS` (macOS) or `sha256sum -c SHA256SUMS` (Linux), and use the repository checkout identified by `source_commit` in the manifest for the installer. In step 5, point `--build` to the extracted directory. The older [2.0.0 DualEye Release](https://github.com/skiyo/pikoo/releases/tag/v2.0.0) has its own source and installer in the ZIP. Verify its outer ZIP against the Release checksums, then verify the extracted files. Use the documentation bundled with that Release for its feature set.

For online tasks, use 2.4 GHz Wi-Fi and a tool-calling Responses or Chat Completions reasoning endpoint. Voice builds also need a compatible Live WSS endpoint with client delegation, PCM, transcripts and Decisions. Use a Responses endpoint with `web_search` for retrieval. Build the core profile with `--wifi` when network access is needed. See [Configuration](configuration.md) for endpoint, model and credential requirements. Local memory works with an empty service configuration.

## 3. Prepare Python and a private configuration directory

Install Python 3.11 or newer and create an isolated environment:

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install pyserial esptool
mkdir -p "$HOME/.config/pikoo"
chmod 700 "$HOME/.config/pikoo"
cp examples/device.example.json "$HOME/.config/pikoo/device.json"
chmod 600 "$HOME/.config/pikoo/device.json"
```

On Windows, activate `.venv\Scripts\Activate.ps1` in PowerShell and use a private folder outside the checkout. USB port names are typically `COM3` rather than Unix device paths. Source build scripts require a Bash environment supported by ESP-IDF.

Edit the private JSON file locally. Replace **every** `YOUR_...` value and the example hostnames with your own Wi-Fi and provider settings. Keep `version: 1` and omit any services you do not use. The default conversation language is `en`; set `agent.language` to `zh-CN` for Chinese. Do not paste the completed JSON into issues or chat logs.

The core profile may omit the entire `live` section. For a voice device you can also create a new private file interactively:

```sh
python tools/configure.py --init "$HOME/.config/pikoo/device.json"
```

Validate it:

```sh
python tools/configure.py --config "$HOME/.config/pikoo/device.json" --dry-run
```

Expected: `Configuration is valid`. Validation checks structure and limits without contacting a provider or USB device; it does not prove that the key, model or endpoint actually works.

## 4. Find the USB port and back up the board

Connect one board directly, close serial monitors and list ports:

```sh
python -m serial.tools.list_ports
```

Use the port that appears when connecting the board: commonly `/dev/cu.usbmodem...` on macOS, `/dev/ttyACM0` on Linux, or `COM3` on Windows. Substitute it for `PORT` below. Linux may require serial-device group permissions; reconnect your login after your administrator grants access.

Create a **new** backup directory outside the repository:

```sh
python tools/device.py backup --port PORT --backup "$HOME/.config/pikoo/board-backup"
```

Expected: a verified full 16 MiB Flash image and a manifest. This backup may include credentials and personal data. Keep it private and associate it with this physical board. The installer checks it before writing; do not edit it or substitute an unrelated board's backup.

## 5. Validate and install

Replace the examples with the selected board and its actual artifact directory.

```sh
BOARD=waveshare-audio-v1.1
BUILD=firmware/build-audio
python tools/device.py install --port PORT --board "$BOARD" --build "$BUILD" \
  --backup "$HOME/.config/pikoo/board-backup" \
  --config "$HOME/.config/pikoo/device.json" --dry-run
python tools/device.py install --port PORT --board "$BOARD" --build "$BUILD" \
  --backup "$HOME/.config/pikoo/board-backup" \
  --config "$HOME/.config/pikoo/device.json"
```

Audio Board and core-only can omit `--config` for a first offline check. DualEye first install requires it. The dry run validates local inputs. The write step verifies that the backup matches the device before writing. Keep power stable. A brief USB re-enumeration is normal. Re-list ports if necessary.

## 6. Check the first interaction

```sh
python tools/device.py diagnose --port PORT --command status
```

- **DualEye:** Send `unmute` if needed, say **“Hi, Pikoo”** and wait for the greeting.
- **Audio Board:** With network and Live configured, send `unmute` if needed, then hold K2 for about one second. Hold again to end the session. Use the [bench checks](hardware-profiles.md) for screen, touch and standby capture.
- **Core only:** Use USB muted standby. The profile starts muted. Send `agent memory {"group":"memory","operation":"list"}` to read stored memory. Add a temporary entry and verify it after reboot as described in [Board profiles](hardware-profiles.md).

Change services or language with `python tools/device.py configure --port PORT --config /absolute/private/device.json`. See [Firmware and USB](firmware.md) for later upgrades and recovery, [User guide](usage.md) for interaction, and [Troubleshooting](troubleshooting.md) for setup problems.
