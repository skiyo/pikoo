# Firmware installation, updates and USB maintenance

**English** | [简体中文](firmware.zh-CN.md) · [Documentation](README.md)

> **Upgrading from an older build?** [Export family data and take a full backup](migration.md) before the first boot with Agent 3.0. The first read can migrate the snapshot format.

## Choose the operation

| Operation | Writes | Prerequisite |
|---|---|---|
| `backup` | A private full-Flash file on the computer | New backup directory, stable USB |
| `install` | Checked board images and supplied configuration | Verified backup matching this board, matching build metadata |
| `upgrade` | Application only for the same partition layout | Matching running board ID and partition table |
| `configure` | Complete private configuration, then reboot | Valid private JSON |
| Family `export` / `import` | Read / replace family snapshot | Muted standby; private file |
| `forget` | Remove private configuration, including Wi-Fi and plugin startup settings | Reboot afterward; family data retained |
| `restore` | All 16 MiB from backup | Same-board verified backup; overwrites current data |

Use [Quick start](getting-started.md) for first install. For maintenance, `device.py upgrade` replaces the application for a matching layout, and `configure` writes private settings. Pass the board and build directory from [Board profiles](hardware-profiles.md). The older interactive `tools/usb-setup.py` retains DualEye defaults.

## Build artifacts and partitions

Build the selected [profile](hardware-profiles.md) with ESP-IDF 5.5.5. Use matching images, `flasher_args.json`, `project_description.json` and `pikoo-board.json` from one build. The installer validates the selected artifact and layout; for app upgrades it also compares the board ID reported by the running device. First install verifies the backup against the connected device, and board/revision selection remains a physical check. The standalone Release BIN contains only the application.

| Partition | Purpose |
|---|---|
| `nvs` | Volume, brightness, orientation and runtime extension switches |
| `phy_init` | Radio initialization data |
| `factory` | Application, 6 MiB, offset `0x20000` |
| `model` | Model resources when present, reserved 4 MiB across profiles |
| `agent_secret` | Replaceable Wi-Fi/service configuration |
| `agent_data` | Local lists, explicit memory, context and write receipts |

Use the checked installer rather than manually guessing offsets. Routine configuration does not require full erase, Flash encryption provisioning or eFuse changes.

The bench `release-manifest.json` identifies the source commit and compiled extensions. `pikoo-board.json` identifies the board and flash layout. Pass `--board` and `--build` explicitly and use the installer from that source commit. Read driver and readiness fields from USB `status`. The dry run checks local files, metadata and partition ranges; the write flow checks the connected device and its flash layout.

## Upgrade and configuration update

Export useful data before an upgrade, then:

```sh
python tools/device.py upgrade --port PORT --board waveshare-dualeye-1.28 --build firmware/build-dualeye --dry-run
python tools/device.py upgrade --port PORT --board waveshare-dualeye-1.28 --build firmware/build-dualeye
python tools/device.py configure --port PORT --config /absolute/private/device.json
python tools/device.py diagnose --port PORT --command status
```

Run `configure` when settings need updating. For Audio Board or Core, substitute the matching `--board` and point `--build` at its build or extracted bench ZIP. Send `unmute` when you intend to resume voice. Same-board application upgrades retain service settings, family data and device preferences, including extension switches. A board or partition mismatch requires investigation and the backed-up first-install flow when appropriate.

## Export and import data

```sh
python tools/local-agent-usb.py --port PORT export /absolute/private/family.json
python tools/local-agent-usb.py --port PORT import /absolute/private/family.json
python tools/local-agent-usb.py --port PORT reboot
```

Export requires a new output file, excludes service credentials and leaves the device muted. The file still contains private lists/memory/context. Import **replaces** the snapshot; it is not a merge. Export the destination's current data before importing when it must be retained. The import limit is 48 KiB after normalization. Reboot applies imported state; then read back the expected entries.

## Remove credentials or recover a board

```sh
python tools/local-agent-usb.py --port PORT forget
python tools/local-agent-usb.py --port PORT reboot
```

This removes Wi-Fi, service settings and plugin startup settings from the private configuration. Family data and USB-persisted extension overrides stay in their respective partitions. Re-provision to use cloud services again. For full same-board recovery:

```sh
python tools/device.py restore --port PORT --backup /absolute/private/board-backup --dry-run
python tools/device.py restore --port PORT --backup /absolute/private/board-backup
```

Restore overwrites all Flash, including newly created data and credentials. The command verifies the restored bytes; reset the board if it remains in download mode. Keep backups private. No automatic family-data merge or cross-board full-Flash migration is provided.

## Diagnostic commands

### Read unfiltered USB results

Close the existing monitor. Open a local 115200 baud serial terminal, with DTR and RTS off and LF line endings. The following uses pySerial from the [quick start](getting-started.md). Do not share the raw session.

```sh
python -m serial.tools.miniterm --dtr 0 --rts 0 --eol LF PORT 115200
```

Enter one line at a time. After `mute` wait for `status` to report `muted=1`, `state=5` and `upload=0`. Exit miniterm with Ctrl+] before opening another USB tool.

```text
mute
status
agent capabilities
agent state
agent memory {"tool":"memory_list","offset":0}
```

| Input | Look for |
|---|---|
| `status` | `diag: board=` and `PIKOO_EXTENSIONS`, including `agent_version` |
| `agent capabilities` | `PIKOO_DEVICE` with `capabilities`, actions and permission metadata |
| `agent state` | `PIKOO_DEVICE` with current microphone, network and available readings |
| `agent memory …` | `PIKOO_AGENT_MEMORY` with local data or an error |
| `agent ask …` | `PIKOO_AGENT_REPLY` from a configured LLM task |

`device.py diagnose` filters its output and omits `PIKOO_DEVICE`, `PIKOO_SCREEN_TOUCH`, `PIKOO_BUTTON` and `PIKOO_RGB`. Its standalone `agent ask` read window is 34 seconds. A weather task can take longer. The bundled `monitor.py` accepts a limited command list. Use the raw console for these cases. [Inspect the device](capabilities.md)

### Routine diagnostics

Use `status` for board identity and `PIKOO_EXTENSIONS`. In muted standby, `agent memory` uses the local store and `agent ask` uses the configured reasoning provider. See [Board profiles](hardware-profiles.md) for commands and per-board controls. Close other monitors before using the raw console or running diagnostics directly.

Check the board, `drivers`, `interaction_preset`, `display_view`, plugin readiness and service configuration in order. The screen USB icon indicates a data host. The separate onboard light indicates charging. [Status walkthrough](troubleshooting.md)

`tools/body.py` queries and controls the body through the shared executor. See the [user guide](usage.md) for commands and [tool contract](family-tools.md) for arguments and receipts.

`device.py diagnose` supports `status`, `wake`, `stop`, `end`, `mute`, `unmute`, `tone`, volume and orientation commands. `wake` can open a paid service session and `tone` produces sound; neither belongs in a silent check. Maintenance tools use muted standby and preserve USB control-line handling. If a port changes after reboot, list devices again instead of repeatedly writing to the old name.

[Troubleshooting](troubleshooting.md) · [Context and storage](context-memory.md)
