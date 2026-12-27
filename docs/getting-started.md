# Build your first Pikoo

**English** | [简体中文](getting-started.zh-CN.md) · [Documentation](README.md)

[Precompiled Audio Board installation](quick-install.md) · [Backups and recovery](firmware.md)

> **For new test devices only.** Installation writes a bootloader, partition table and application. Existing Pikoo owners should first [identify the layout and back up](storage.md). A normal application upgrade cannot create the memory partition. Never experiment on your only copy of family data.

An adult can start with an offline experiment, then choose whether to connect a voice or image service. No board yet? Run the [speaker and viewfinder examples](../examples/README.md) with simulated responses. Follow these steps with a new board.

**Choose one installation path.** For the Audio Board ZIP, follow the [package guide](quick-install.md). For a source build, continue below. Check the local board first. The [synthetic test](stability.md#sample-check) can verify the media stack before a person makes a call.

## 1. Select the target

| First activity | Physical board | `--board` |
|---|---|---|
| [Read back a memory over USB](local-agent.md) | ESP32-S3 Core | `esp32s3-core` |
| [Ask for a wink](dualeye.md) | Waveshare non-touch DualEye 1.28 | `waveshare-dualeye-1.28` |
| [Show an object](camera.md) | Audio Board v1.1 with camera and rear display | `waveshare-audio-v1.1` |

Check the model, PCB revision and connections. Use 16 MiB Flash, 8 MiB octal PSRAM, stable USB power and a data cable. See [Board profiles](hardware-profiles.md) and [Hardware](hardware.md).

## 2. Build the firmware

Start with a new device. Activate ESP-IDF 5.5.5 in a Bash shell. Use one checkout for the builder, firmware and USB tools. Select **one** of the [board IDs](hardware-profiles.md) above.

```sh
git clone https://github.com/skiyo/pikoo.git
cd pikoo
idf.py --version
BOARD=waveshare-audio-v1.1
bash tools/build-device.sh --board "$BOARD"
```

Use `firmware/build-audio`, `firmware/build-dualeye` or `firmware/build-core` for Audio Board, DualEye or Core respectively. The default source builds for both voice boards embed the [non-commercial detector](../models/hi-pikoo/README.md). [CI](release.md) packages Core and a separate round build without the detector. If model validation fails, check `SHA256SUMS` and the policy from the same checkout.

## 3. Prepare a private configuration directory

Use the activated ESP-IDF Python with pySerial and esptool.

```sh
mkdir -p "$HOME/.config/pikoo"
chmod 700 "$HOME/.config/pikoo"
```

**First, check the device offline.** Save `{"version":1}` as a private `device-offline.json` if you want to provision offline settings. DualEye first install requires `--config` and accepts this minimal file. Core and Audio Board first install can omit the configuration.

```sh
(set -C; printf '%s\n' '{"version":1}' > "$HOME/.config/pikoo/device-offline.json")
python tools/configure.py --config "$HOME/.config/pikoo/device-offline.json" --dry-run
```

The first command refuses to overwrite an existing file. If the file already exists, inspect its contents privately before using it. The second checks the format without connecting to USB.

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

Keep `BOARD` from step 2, choose the matching `BUILD` directory and replace `PORT` with your port. The example uses Audio Board.

```sh
# Audio Board example
BUILD=firmware/build-audio
CONFIG="$HOME/.config/pikoo/device-offline.json"

python tools/device.py install --port PORT --board "$BOARD" --build "$BUILD" \
  --backup "$HOME/.config/pikoo/board-backup" --config "$CONFIG" --dry-run
```

**Write only after the local check passes.** The next command writes the bootloader, partition table, application and private configuration. Verify the port and the backup from this exact board. Stop if either differs.

```sh
python tools/device.py install --port PORT --board "$BOARD" --build "$BUILD" \
  --backup "$HOME/.config/pikoo/board-backup" --config "$CONFIG"
```

A dry run checks local inputs. The write checks the attached board against the backup. Stop on any mismatch. On first boot use `status` to check the board ID and `agent_version` 3.

## 6. Verify Agent 3.0 offline

Run `python tools/device.py diagnose --port PORT --command status` with other monitors closed. Check the board name and `"agent_version":3` in `PIKOO_EXTENSIONS`. If missing, [check the image and USB output](troubleshooting.md) before trying new tools.

On any profile, [save, reboot, read back and remove a test record](usage.md#try-the-local-tools). The same record ID after restart proves that the write persisted.

### Configure online services after the offline memory check

Copy the [public example](../examples/device.example.json) and replace endpoints, models and credentials, or use the setup helper to create a private `device.json`. Omit services you do not use.

```sh
python tools/configure.py --init "$HOME/.config/pikoo/device.json" --language en
python tools/configure.py --config "$HOME/.config/pikoo/device.json" --dry-run
```

`--init` requires a new path. When using the copied example, start with the validation command. Configure Live for speech, LLM for text tasks and Search for web retrieval. [Configuration reference](configuration.md)

When you need online functions, provision the complete private configuration with `python tools/device.py configure --port PORT --config /absolute/private/device.json`. After reboot check Wi-Fi, device time and the services needed for the task. Online Core builds require Wi-Fi from [Board profiles](hardware-profiles.md#choose-a-build).

- **DualEye voice:** Send `unmute` if needed and say the full **“Hi, Pikoo”** phrase.
- **Audio Board.** Power on into standby. After [configuring Live](configuration.md), point the camera at something safe. Hold K1 for one second to call. Speech and images may leave the device and incur charges. Speak after the connected cue. Hold K1 again to end.
- **USB text and search:** Stay in muted standby and configure LLM. Configure Search when needed and check source links using the [User guide](usage.md#time-weather-and-search).

See [Firmware and USB](firmware.md) for upgrades and recovery or [Troubleshooting](troubleshooting.md) for setup problems.

## Hand the device over together

Teach everyone to mute with BOOT on [DualEye](dualeye.md) or USB `mute` on [Audio Board](audio-board.md). Check both the lens and microphone indicators.
