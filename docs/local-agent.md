# ESP32-S3 Core · a USB experiment

**English** | [简体中文](local-agent.zh-CN.md) · [Documentation](README.md)

**A storage test without voice.** The shared runtime and SQLite work on this profile. Start in muted maintenance and run `memory status` and `memory check`. A healthy store reports `backend=sqlite` and `ok=true` in its JSON. Verify counts after an intentional test write and restart. No SD card or model key is needed. Use [recovery guidance](storage.md) if storage is unavailable.

The [`esp32s3-core` profile](../firmware/boards/esp32s3-core.json) runs the same [Agent Core](../firmware/core/README.md) as the two voice boards. Start here to test device state and persistent memory with a USB cable. The default build has no enabled peripherals, wake model or network connection.

## Read capabilities without a provider

Use an ESP32-S3 with 16 MiB flash, 8 MiB octal PSRAM and native USB. Follow [first installation](getting-started.md) with `BOARD=esp32s3-core`, or check the source identity of a [Core CI package](release.md). Close other serial monitors and replace `PORT` below.

```sh
python tools/device.py diagnose --port PORT --command mute
python tools/device.py diagnose --port PORT --command status
python tools/device.py diagnose --port PORT --command 'agent capabilities'
python tools/device.py diagnose --port PORT --command 'agent state'
```

1. Wait for muted standby. Check the board ID and Agent version in `status`.
2. Compare the two `PIKOO_DEVICE` responses. Capabilities list actions and dependencies. State reports current measurements. Missing audio and display controls are expected here.
3. [Save a disposable fact](usage.md#try-the-local-tools), reboot, find its ID and remove it. These direct memory commands use local storage without a model.

If no receipt appears, check the [raw console](firmware.md) and [storage state](troubleshooting.md). Stop writes on a storage error.

A successful Core test covers the common Agent and storage. To check sampling and packet handling without a voice board, run the [host tests](development.md) on the computer. Real provider receipts require a configured Audio Board video session.

## Add text reasoning

To try web questions, build the network variant from an active ESP-IDF environment. Keep its output separate from the default Core image.

```sh
PIKOO_BUILD_DIR=build-core-wifi bash tools/build-device.sh --board esp32s3-core --wifi
```

[Install the matching build](firmware.md) from `firmware/build-core-wifi` and [configure Wi-Fi, LLM and optional Search](configuration.md). In muted standby with a synced clock, send `agent ask What day is it?` via the raw console. Expect `PIKOO_AGENT_REPLY`. A text task sends input to your chosen service.

For a microphone or a camera choose a [voice board](hardware-profiles.md). To integrate a new peripheral, start with the [plugin SDK](plugin-sdk.md).
