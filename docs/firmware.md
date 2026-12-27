# Firmware installation, updates and USB maintenance

**English** | [简体中文](firmware.zh-CN.md) · [Documentation](README.md)

[Precompiled Audio Board installation](quick-install.md)

[Audio Board diagnostics and acceptance](stability.md)

For the current Audio Board release, an existing layout 2 installation can use an application-only upgrade. Use a fresh backup and the package's own tools. Check the image digest, firmware version and an idle [local loopback](stability.md#sample-check) after reboot. If any check fails, keep the backup and do not provision over an unknown configuration.

## Choose what needs to change

- **Add a driver, change a Skill or switch boards** · Build from the matching [profile](hardware-profiles.md). Plugins and Skills are compiled into the image. For a different board, follow [first installation](getting-started.md).
- **Choose providers or set a volume ceiling** · Update the complete [private configuration](configuration.md) over USB.
- **Check an installed capability** · Read `agent capabilities` and `agent state` in muted standby. [Compare a minimal Core build](local-agent.md) before diagnosing missing hardware.

> **Identify the current layout first.** Install on new hardware. Upgrade an application only on the same layout. For the old layout run the [migration preflight](storage.md). SQLite uses schema v4. Back up the current database and card separately before upgrading. Native exports use `PIKOO4`. Family restore accepts `PIKOO3` and `PIKOO4`. Legacy JSON imports require `version: 2`. Preserve the Flash image on storage errors. [USB commands](usb.md)

## Choose the operation

| Operation | Writes | Prerequisite |
|---|---|---|
| `backup` | A private full-Flash file on the computer | New backup directory, stable USB |
| `install` | Checked board images and supplied configuration | Verified backup matching this board, matching build metadata |
| `migrate-layout` | New partition table and application | Exact Pikoo layout 1 and a new backup. See [Shared activities and local files](storage.md) |
| `upgrade` | Application only for the same partition layout | Matching running board ID and partition table |
| `configure` | Complete private configuration, then reboot | Valid private JSON |
| Family `export` or `export --legacy` | Create native or compatible legacy private backup | Muted maintenance, new file |
| Family `restore` or `import` | Replace the working database from native backup or v2 JSON respectively | Back up first. Verify after reboot. |
| `forget` | Remove private configuration, including Wi-Fi and plugin startup settings | Reboot afterward; family data retained |
| `restore` | All 16 MiB from backup | Same-board verified backup; overwrites current data |

Follow [Quick start](getting-started.md) for installation. Use `upgrade` only for a rebuild with the same board, partitions and data formats. Use `configure` for private settings.

## Build artifacts and partitions

Build the selected [profile](hardware-profiles.md) with ESP-IDF 5.5.5. Use matching images, `flasher_args.json`, `project_description.json` and `pikoo-board.json` from one build. The installer validates the selected artifact and layout; for app upgrades it also compares the board ID reported by the running device. First install verifies the backup against the connected device, and board/revision selection remains a physical check.

Use a fresh build directory after updating the Audio Board video defaults. An existing `sdkconfig` can keep older settings. Check `CONFIG_SPIRAM_FETCH_INSTRUCTIONS=y` and `CONFIG_LWIP_UDP_RECVMBOX_SIZE=16`. At startup the video build copies the instruction segment into octal PSRAM. This costs about 3 MiB on the current build and reduces competition for Flash access while the CPU handles audio, JPEG decoding, video encoding and card writes. Read-only assets stay in Flash. The larger UDP mailbox is for bursts in the local peer test. Production Live still uses the configured TCP proxy.

| Partition | Purpose |
|---|---|
| `nvs` | Volume, brightness, orientation and runtime extension switches |
| `phy_init` | Radio initialization data |
| `factory` | Application, 6 MiB, offset `0x20000` |
| `model` | Model resources when present, reserved 4 MiB across profiles |
| `agent_secret` | Replaceable Wi-Fi/service configuration |
| `agent_data` | 256 KiB read-only migration source |
| `agent_memory` | 2 MiB for SQLite facts, progress, lists and receipts |

Use the checked installer rather than manually guessing offsets. Routine configuration does not require full erase, Flash encryption provisioning or eFuse changes.

Use `pikoo-board.json` and `status` to cross-check board and plugin selection. [Core and detector-free Audio Board ZIPs](release.md) also include a source commit and checksums. A dry run checks local files only.

## Upgrade and configuration update

Export family data first. Check the **same layout** and the board in the local preflight.

```sh
python tools/device.py upgrade --port PORT --board waveshare-dualeye-1.28 --build firmware/build-dualeye --dry-run
```

**The next line writes the application.** Continue only if the build and running device match. A reset can interrupt a call.

```sh
python tools/device.py upgrade --port PORT --board waveshare-dualeye-1.28 --build firmware/build-dualeye
```

**Optional configuration change.** This replaces private settings, reboots and can enable paid online services. Keep a private copy first. Skip this step to keep current settings.

```sh
python tools/device.py configure --port PORT --config /absolute/private/device.json
```

After reboot, check the port again and read the current state.

```sh
python tools/device.py diagnose --port PORT --command status
```

Use `configure` for settings changes. Substitute the matching board and local build directory. An application-only update keeps service configuration, family data and preferences. Use `unmute` to resume voice.

## Export and restore

Export to a new private file. The device remains muted. Restoration replaces the current database. Back up first and follow [Shared activities and local files](storage.md).

## Remove credentials or recover a board

**Remove credentials only if intended.** Save a private copy of Wi-Fi and provider settings first. The device loses access to those services until reconfigured.

```sh
python tools/local-agent-usb.py --port PORT forget
python tools/local-agent-usb.py --port PORT reboot
```

This removes Wi-Fi, service settings and plugin startup settings from the private configuration. Family data and USB-persisted extension overrides stay in their respective partitions. Re-provision to use cloud services again. Check the full image locally before recovery on this board.

```sh
python tools/device.py restore --port PORT --backup /absolute/private/board-backup --dry-run
```

**This overwrites all 16 MiB, including credentials and family data.** Changes since backup will be lost. Deleted information can return. Use only a verified image of this device.

```sh
python tools/device.py restore --port PORT --backup /absolute/private/board-backup
```

Before restoring an older image to a bootable board, export current family data and leave it muted. A database check blocks direct downgrade with new photo links. Reserve ROM recovery for an unbootable device, where link status is unavailable.

Reset if the board stays in download mode. Verify the boot result and storage layout before enabling services.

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

`device.py diagnose` and `monitor.py` display device, button, touch, RGB, body and Agent receipts. Standalone `agent ask` waits up to 80 seconds for network setup and the reply. With a registered monitor the command is queued and its receipt appears in that monitor. A queue acknowledgement does not confirm execution.

### Routine diagnostics

Use `status` for board identity and `PIKOO_EXTENSIONS`. In muted standby, `agent memory` uses the local store and `agent ask` uses the configured reasoning provider. See [Board profiles](hardware-profiles.md) for commands and per-board controls. Close other monitors before using the raw console or running diagnostics directly.

Check the board, `drivers`, `interaction_preset`, `display_view`, plugin readiness and service configuration in order. The screen USB icon indicates a data host. The separate onboard light indicates charging. [Status walkthrough](troubleshooting.md)

`tools/body.py` queries and controls the body through the shared executor. See the [user guide](usage.md) for commands and [tool contract](family-tools.md) for arguments and receipts.

`device.py diagnose` supports `status`, `session trace`, `wake test on`, `wake test off`, `wake`, `stop`, `end`, `mute`, `unmute`, `tone`, volume and orientation commands. `wake` can open a paid service session and `tone` produces sound; neither belongs in a silent check. Maintenance tools use muted standby and preserve USB control-line handling. If a port changes after reboot, list devices again instead of repeatedly writing to the old name.

[Troubleshooting](troubleshooting.md) · [Context and storage](context-memory.md)
