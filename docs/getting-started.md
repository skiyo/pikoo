# Quick start

**English** | [简体中文](getting-started.zh-CN.md)

## 1. Select the target

| Physical board | `--board` |
|---|---|
| ESP32-S3 minimal Agent | `esp32s3-core` |
| Waveshare non-touch DualEye 1.28 | `waveshare-dualeye-1.28` |
| Waveshare round Audio Board v1.1 | `waveshare-audio-v1.1` |

Check the model, PCB revision and connections. Use 16 MiB Flash, 8 MiB octal PSRAM, stable USB power and a data cable. See [Board profiles](hardware-profiles.md) and [Hardware](hardware.md).

## 2. Obtain matching firmware and installer

Download the ZIP for your board from [Software checks on main](https://github.com/skiyo/pikoo/actions/runs/48207854415), or [build the selected profile](hardware-profiles.md#choose-a-build). After extraction, run `shasum -a 256 -c SHA256SUMS` on macOS or `sha256sum -c SHA256SUMS` on Linux in the artifact directory. Read `source_commit` in `release-manifest.json`, check out that commit and run USB tools from that source root. Point `--build` to the extracted bench directory or your local build.

The published [2.0.0 DualEye package](https://github.com/skiyo/pikoo/releases/tag/v2.0.0) uses the source and installer from that release. Verify the downloaded archive and then its extracted files, and follow the bundled documentation.

## 3. Prepare Python and a private configuration directory

Use Python 3.11 or newer. The examples below use Bash.

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install pyserial esptool
mkdir -p "$HOME/.config/pikoo"
chmod 700 "$HOME/.config/pikoo"
```

On Windows use `.venv\Scripts\Activate.ps1` in PowerShell, create a private directory outside the checkout and substitute literal quoted paths for the shell variables shown below. Source builds use an ESP-IDF-supported Bash environment.

**First, check the device offline.** Save `{"version":1}` as a private `device-offline.json` if you want to provision offline settings. DualEye first install requires `--config` and accepts this minimal file. Core and Audio Board first install can omit the configuration.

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

Replace `PORT` with the actual port and select the `BOARD` and `BUILD` values from [Board profiles](hardware-profiles.md#choose-a-build). This Audio Board example uses the minimal offline JSON from step 3.

```sh
BOARD=waveshare-audio-v1.1
BUILD=firmware/build-audio
CONFIG="$HOME/.config/pikoo/device-offline.json"

python tools/device.py install --port PORT --board "$BOARD" --build "$BUILD" \
  --backup "$HOME/.config/pikoo/board-backup" --config "$CONFIG" --dry-run
python tools/device.py install --port PORT --board "$BOARD" --build "$BUILD" \
  --backup "$HOME/.config/pikoo/board-backup" --config "$CONFIG"
```

For a bench ZIP, point `BUILD` at the extracted package. On Audio Board or Core you can omit `--config "$CONFIG"` from both commands if you skipped the offline file. The dry run checks local inputs. The write step matches the full backup to the connected board before writing. Keep power stable and list ports again if the device re-enumerates.

## 6. Check the first interaction

Run `python tools/device.py diagnose --port PORT --command status` and verify the board and expected plugin states. Follow the [offline memory example](usage.md#try-the-local-tools) to write a disposable USB memory item, read it after reboot and remove it. This path works on all three profiles.

### Configure online services after the offline memory check

Copy the [public example](../examples/device.example.json) and replace endpoints, models and credentials, or use the setup helper to create a private `device.json`. Omit services you do not use.

```sh
python tools/configure.py --init "$HOME/.config/pikoo/device.json"
python tools/configure.py --config "$HOME/.config/pikoo/device.json" --dry-run
```

`--init` requires a new path. When using the copied example, start with the validation command. Configure Live for speech, LLM for text tasks and Search for web retrieval. [Configuration reference](configuration.md)

When you need online functions, provision the complete private configuration with `python tools/device.py configure --port PORT --config /absolute/private/device.json`. After reboot check Wi-Fi, device time and the services needed for the task. Online Core builds require Wi-Fi from [Board profiles](hardware-profiles.md#choose-a-build).

- **DualEye voice:** Send `unmute` if needed and say the full **“Hi, Pikoo”** phrase.
- **Audio Board voice:** With battery power, switch ON. Wait for the connection cue and Live greeting to finish. After standby, say “Hi, Pikoo”. If explicitly muted, first send `unmute` over USB.
- **USB text and search:** Stay in muted standby and configure LLM. Configure Search when needed and check source links using the [User guide](usage.md#try-the-local-tools).

See [Firmware and USB](firmware.md) for upgrades and recovery or [Troubleshooting](troubleshooting.md) for setup problems.
