# Move an existing device to Agent 3.0

**English** | [简体中文](migration.zh-CN.md) · [Documentation](README.md)

Use this guide **before booting the new firmware**. For a new board start with [Quick start](getting-started.md). If already on Agent 3.0, preserve a fresh backup before making further changes.

| Identifier | Meaning |
|---|---|
| `agent_version: 3` in `PIKOO_EXTENSIONS` | Device-side Agent generation |
| `version` and `source_commit` in the build manifest | Firmware label and exact source. Multiple commits can use `2.0.0`. |
| `device.json` v1 / plugin SDK v1 | Private configuration format / C++ source interface |
| Family snapshot v2 | Structured records with stable IDs. The old reader only understands v1. |

## 1. Capture the old state

With the old matching tools, close serial monitors. Record the board, running version and build identity. Store a family export if supported, then a verified full Flash backup outside Git. Use two fresh paths. Keep your private configuration separately.

```sh
python tools/device.py diagnose --port PORT --command status
python tools/local-agent-usb.py --port PORT export /absolute/private/before-agent3.json
python tools/device.py backup --port PORT --backup /absolute/private/before-agent3-flash
```

A family export omits credentials. The full backup contains them and should include a verified 16 MiB image and manifest. Stop if verification fails. Keep these files tied to the original board.

## 2. Upgrade the application

With the [matching new installer and artifact](getting-started.md), specify your own board and directory. Example for Audio Board only. Run the second line only after the dry run succeeds.

```sh
python tools/device.py upgrade --port PORT --board waveshare-audio-v1.1 --build firmware/build-audio --dry-run
python tools/device.py upgrade --port PORT --board waveshare-audio-v1.1 --build firmware/build-audio
```

The dry run checks local files. The write checks board identity and layout. A mismatch requires investigation before using [the backed-up install path](firmware.md). A same-layout upgrade preserves the data partitions. **On startup**, the device converts v1 memory strings to `fact` records with `source: legacy`, keeps lists, history and receipts, then writes and verifies the other slot before switching. The expanded snapshot must still fit 48 KiB.

## 3. Verify before resuming daily use

- Confirm Agent 3 in `status`. In muted standby inspect `agent capabilities`, `agent state` and `agent memory {"tool":"memory_list"}` in the [raw console](firmware.md). Check an existing record, then [test persistence](usage.md#try-the-local-tools) with disposable data.
- Keep configuration version 1. Check [time zone, gain ceiling and USB overrides](configuration.md). Use `memory_*` operations. The old `family_memory` text format remains for USB compatibility only. Screen sleep is separate from brightness.
- On Audio Board, K1 now operates the camera and K2 handles conversation. Ignore the K2 shutter sequence in the archived 2.1.0-rc.1 instructions. [Current controls](audio-board.md)

## 4. Recovery and rollback

If storage is unavailable, keep both backups and inspect the version, size and error before writing again. Import **replaces** family data. Never send a v2 export to a v1-only reader. To return to the exact earlier state, use [full restore](firmware.md) with the verified pre-upgrade backup of this board. This overwrites every partition, including later changes and credentials. Save any new data separately first. After recovery, check the original version and read back the old records.
