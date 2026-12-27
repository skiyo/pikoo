#!/usr/bin/env python3
"""USB installation, bounded upgrades, diagnostics and exact factory recovery.

Use the packaged Python dependencies or ESP-IDF 5.5.5. Keep backups private.
"""
import argparse
import hashlib
import json
import os
import re
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import time
from hardware_profiles import DEFAULT_BOARD, board_ids, load_profile
from monitor_control import registered_socket, command as monitor_command, diagnostic, wait_seconds, video_checks

ROOT = Path(__file__).resolve().parents[1]
FLASH_SIZE = 16 * 1024 * 1024
BOARDS = board_ids()
EXTENSIONS = {'wifi', 'button', 'audio', 'volume', 'wake', 'display', 'touch', 'rgb', 'sd', 'camera'}


def partitions(raw):
    result = {}
    for pos in range(0, min(len(raw), 0xC00), 32):
        magic, kind, subtype, offset, size, label, flags = struct.unpack_from('<HBBII16sI', raw, pos)
        if magic == 0xEBEB and hashlib.md5(raw[:pos], usedforsecurity=False).digest() != raw[pos+16:pos+32]:
            raise ValueError("Partition table checksum mismatch")
        if magic in (0xFFFF, 0xEBEB):
            break
        if magic != 0x50AA:
            raise ValueError('Invalid partition table')
        name = label.split(b'\0')[0].decode('ascii')
        if not size or offset + size > FLASH_SIZE or name in result:
            raise ValueError('Invalid partition bounds')
        result[name] = dict(kind=kind, subtype=subtype, offset=offset, size=size, flags=flags)
    if not result:
        raise ValueError('Empty partition table')
    ranges = sorted((p['offset'], p['offset']+p['size']) for p in result.values())
    if any(a[1] > b[0] for a, b in zip(ranges, ranges[1:])):
        raise ValueError('Overlapping partitions')
    return result


def build_marker(build, board):
    load_profile(board)
    marker = json.loads((build/'pikoo-board.json').read_text())
    if not isinstance(marker, dict):
        raise ValueError('Invalid Pikoo board marker')
    extensions = marker.pop('extensions', None)
    if marker.get('layout') not in (1,2) or marker != {'board': board, 'flash_bytes': FLASH_SIZE, 'layout': marker.get('layout')} or board not in BOARDS:
        raise ValueError(f'Build marker does not match selected board {board} and supported layout')
    if (not isinstance(extensions, list) or
        any(not isinstance(value, str) or value not in EXTENSIONS for value in extensions) or
        len(extensions) != len(set(extensions))):
        raise ValueError('Invalid build extension list')
    marker['extensions'] = extensions
    return marker


ROUND_BOARD = 'waveshare-audio-v1.1'


def verify_round_image(build, app, extensions):
    video = {'camera', 'display', 'audio', 'button', 'wifi'}.issubset(extensions)
    profile = b'pikoo-k1-live-v2' if video else b'pikoo-k1-voice-v2'
    image = app.read_bytes()
    trial = b'pikoo-k1-qvga-v2\0' in image
    if trial and video:
        profile = b'pikoo-k1-qvga-v2'
    identity = build / 'pikoo.bin.identity'
    if profile + b'\0' not in image or not identity.is_file():
        raise ValueError('Expected a K1 Audio Board image. Rebuild the selected board.')
    expected = ['QVGA' if trial else 'ON' if video else 'OFF', hashlib.sha256(image).hexdigest()]
    for name in ('pikoo-board.json', 'pikoo-dependencies.lock'):
        expected.append(hashlib.sha256((build/name).read_bytes()).hexdigest())
    if identity.read_text().split() != expected:
        raise ValueError('Build identity mismatch. Do not mix build directories.')


def build_files(build, board=DEFAULT_BOARD):
    build = build.resolve()
    description = json.loads((build/'project_description.json').read_text())
    if description.get('target') != 'esp32s3' or description.get('project_name') != 'pikoo':
        raise ValueError('Expected Pikoo ESP32-S3 build')
    marker = build_marker(build, board)
    args = json.loads((build/'flasher_args.json').read_text())
    files = []
    for address, name in args['flash_files'].items():
        p = (build/name).resolve()
        offset = int(address, 16)
        if not p.is_relative_to(build) or not p.is_file() or offset < 0 or offset+p.stat().st_size > FLASH_SIZE:
            raise ValueError('Invalid build image path or bounds')
        files.append((offset, p))
    table = partitions((build/'partition_table/partition-table.bin').read_bytes())
    expected = {'nvs': (0x9000, 0x10000), 'factory': (0x20000, 6*1024*1024)}
    for key, (offset, size) in expected.items():
        if key not in table or (table[key]['offset'], table[key]['size']) != (offset, size):
            raise ValueError('Unexpected Pikoo partition layout')
    if marker['layout']==2:
        validate_layout(table)
    for start, p in files:
        end = start+((p.stat().st_size+4095)//4096)*4096
        for name in ('nvs','agent_secret','agent_data','agent_memory'):
            protected=table.get(name)
            if protected and start<protected['offset']+protected['size'] and end>protected['offset']:
                raise ValueError('Build images would overwrite private NVS')
    apps = [p for start, p in files if start == table['factory']['offset']]
    if len(apps) != 1 or not 0 < apps[0].stat().st_size <= table['factory']['size']:
        raise ValueError('Missing or oversized factory application')
    if board == ROUND_BOARD:
        verify_round_image(build, apps[0], marker['extensions'])
    return files, table


def validate_layout(table, previous=None, image=None):
    expected = {
        "nvs": (1, 2, 0x9000, 0x10000),
        "phy_init": (1, 1, 0x19000, 0x1000),
        "factory": (0, 0, 0x20000, 0x600000),
        "model": (1, 130, 0x620000, 0x400000),
        "agent_secret": (1, 2, 0xA20000, 0x10000),
        "agent_data": (1, 2, 0xA30000, 0x40000),
        "agent_memory": (1, 129, 0xA70000, 0x200000),
    }
    required = {n: dict(kind=k, subtype=t, offset=a, size=z, flags=0)
                for n, (k,t,a,z) in expected.items()}
    if table != required:
        raise ValueError("Expected the exact append-only Pikoo layout 2")
    if previous is not None:
        required.pop("agent_memory")
        if previous != required:
            raise ValueError("Source must have the unmodified Pikoo layout 1")
        if image is None or len(image)!=FLASH_SIZE or image[0xA70000:0xC70000] != b"\xff"*0x200000:
            raise ValueError("New memory range is not blank. No write attempted.")


def migrate(port, folder, table, files, board):
    # Only a table and an app can be written here. Never run full install.
    images = [(a,f) for a,f in files if a in (0x8000,0x20000)]
    if sorted(a for a,_ in images)!=[0x8000,0x20000]:
        raise ValueError("Missing partition table or app")
    tab = dict(images)[0x8000].read_bytes()
    if len(tab)>4096 or partitions(tab)!=table:
        raise ValueError("Partition payload differs from validated layout")
    folder.mkdir(mode=0o700, parents=True, exist_ok=False)
    subprocess.run([sys.executable, str(ROOT/'tools/local-agent-usb.py'),
                    '--port',port,'export',str(folder/'family-v2.json')],check=True)
    family = json.loads((folder/'family-v2.json').read_bytes())
    if family.get("version") != 2 or family.get("history"):
        raise ValueError("Expected a v2 family backup without dialogue")
    info = esptool(port,'--after','no_reset','flash_id')
    if not re.search(r"Detected flash size:\s*16\s*MB\b", info, re.I):
        raise ValueError("Migration requires a verified 16 MiB ESP32-S3 device")
    raw=folder/'factory-full.bin'
    esptool(port,'--before','no_reset','--after','no_reset','read_flash' ,'0',hex(FLASH_SIZE),raw,'--no-progress')
    data=raw.read_bytes()
    esptool(port,'--before','no_reset','--after','no_reset','verify_flash','0',raw)
    manifest={'board':board,'bytes':len(data),
              'family_sha256':hashlib.sha256((folder/'family-v2.json').read_bytes()).hexdigest(),
              'full_backup_sha256':hashlib.sha256(data).hexdigest()}
    (folder/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
    checked_backup(folder)
    validate_layout(table,partitions(data[0x8000:0x9000]),data)
    args=[v for a,f in sorted(images) for v in (hex(a),f)]
    esptool(port,'--before','no_reset','--after','no_reset','write_flash',*args)
    esptool(port,'--before','no_reset','verify_flash',*args)
    print("Layout and app verified. Check memory check and record counts on first boot.")


def checked_backup(folder):
    raw = folder/'factory-full.bin'
    manifest = json.loads((folder/'manifest.json').read_text())
    if raw.stat().st_size != FLASH_SIZE or hashlib.sha256(raw.read_bytes()).hexdigest() != manifest['full_backup_sha256']:
        raise ValueError('Factory backup checksum or size mismatch')
    return raw


def installation_layout(raw_table, backup):
    """An erased table alone cannot distinguish a new chip from damaged data."""
    if raw_table == b'\xff' * 4096:
        with backup.open('rb') as source:
            erased = b'\xff' * 65536
            if all(source.read(len(erased)) == erased for _ in range(FLASH_SIZE // len(erased))):
                return {}
        raise ValueError('Empty partition table with other data present. Keep the backup and inspect before installation.')
    return partitions(raw_table)


def guard_older_image(port, backup):
    # Search only the executable, not the private partitions or a stale
    # app tail. Both native format constants live in the app's rodata.
    with backup.open("rb") as source:
        source.seek(0x20000)
        prefix = source.read(128 * 1024)
    if b"PIKOO4\n" in prefix and b"episode_photos" in prefix:
        return
    rows = serial_response(port, "status")
    running = [r for r in rows if "diag: board=" in r]
    if not running:
        # Preserve the explicit ROM recovery path for an unbootable unit.
        print("No running app found. Full recovery cannot check later data or photo links.")
        return
    if not all(field in running[-1].split() for field in ("state=5", "muted=1", "upload=0")):
        raise ValueError("Before restoring an older image, export the current family database and leave the board muted.")
    responses = serial_response(port, "memory check --deep", 60)
    lines = [line.split("PIKOO_AGENT_MEMORY ",1)[1] for line in responses if "PIKOO_AGENT_MEMORY " in line]
    state = json.loads(lines[-1]) if lines else {}
    if not isinstance(state, dict) or state.get("ok") is not True:
        raise ValueError("Cannot check the current family database. Keep the newer app and preserve a full backup.")
    if state.get("schema", 3) >= 4 and state.get("photo_links") != 0:
        raise ValueError("Photo links prevent direct downgrade. Restore a v4-compatible image instead.")


def esptool(port, *args):
    # Capture output; only return a concise result. No credential material is printed.
    command = [sys.executable, '-m', 'esptool', '--chip', 'esp32s3', '--port', port, '--baud', '460800', *map(str, args)]
    result = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if result.returncode:
        raise RuntimeError('USB operation failed; check cable, selected port and download mode. '+result.stdout[-1500:])
    return result.stdout


def write(port, images, keep_download=False):
    args = ['--after', 'no_reset' if keep_download else 'hard_reset', 'write_flash']
    for address, p in images:
        args.extend([hex(address), str(p)])
    esptool(port, *args)
    print('Flash write and device digest verification passed.')


def serial_response(port, command, seconds=3):
    from usb_serial import ConsoleSerial
    s = ConsoleSerial(port=None, baudrate=115200, timeout=.1)
    s.dtr = False
    s.rts = False
    s.port = port
    s.open()
    raw = bytearray()
    try:
        until = time.monotonic()+1
        while time.monotonic() < until:
            s.read(4096)
        s.write((command+'\n').encode())
        s.flush()
        until = time.monotonic()+seconds
        while time.monotonic() < until:
            raw.extend(s.read(4096))
            if command in video_checks and any(
                    line.startswith((b"PIKOO_VIDEO preflight=", b"PIKOO_VIDEO busy")) or
                    (line.startswith(b"PIKOO_VIDEO result=") and
                     (command == "video check" or not line.startswith(b"PIKOO_VIDEO result=ok ")))
                    for line in raw.split(b"\n")[:-1]):
                break
            if command == 'touch calibrate' and any(
                    line.startswith(b'PIKOO_CALIBRATION ') and b'points=' not in line
                    for line in raw.split(b'\n')[:-1]):
                break
            if command.startswith(('memory ', 'agent memory ')) and b'PIKOO_AGENT_MEMORY ' in raw:
                if b'\n' in raw[raw.index(b'PIKOO_AGENT_MEMORY '):]:
                    break
            if command.startswith('agent ask ') and b'PIKOO_AGENT_REPLY ' in raw:
                if b'\n' in raw[raw.index(b'PIKOO_AGENT_REPLY '):]:
                    break
    finally:
        s.close()
    # Diagnostic firmware prints no secrets; exclude general framework logs.
    return raw.decode(errors='replace').splitlines()


def serial_command(port, command, seconds=3):
    for line in serial_response(port, command, seconds):
        if diagnostic(line):
            print(line)


def diagnose_command(p, value):
    if ('\n' in value or '\r' in value or '\0' in value or
        not value or len(value.encode()) > 511):
        p.error('Choose one USB command of at most 511 bytes')
    return value


def release_monitor(port):
    target=registered_socket(port)
    if not target:
        return
    # Maintenance must stop capture/playback without the user's explicit-End
    # semantics, which erase the NVS conversation identity. Mute is transient;
    # the next boot restores ordinary standby with the existing topic.
    monitor_command(target,'mute')
    time.sleep(.2)
    monitor_command(target,'close-monitor')
    until=time.monotonic()+3
    while target.exists() and time.monotonic()<until:
        time.sleep(.05)
    if target.exists():
        raise RuntimeError('Pikoo monitor did not release USB. Close it before flashing.')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('action', choices=['backup','migrate-layout','install', 'upgrade', 'configure', 'restore', 'diagnose'])
    p.add_argument('--port', required=True)
    p.add_argument('--board', choices=BOARDS, default=DEFAULT_BOARD)
    p.add_argument('--build', type=Path)
    p.add_argument('--config', type=Path)
    p.add_argument('--agent-file', type=Path, help='Private AGENT.md. With configure, omit --config for an Agent-only update.')
    p.add_argument('--search-file', type=Path, help='Private search service JSON. Replace only the search provider and key.')
    p.add_argument('--backup', type=Path)
    p.add_argument('--command', default='status', help='One USB console command')
    p.add_argument('--dry-run', action='store_true')
    a = p.parse_args()
    if a.agent_file and a.action != 'configure' and (not a.config or a.action not in ('install','upgrade')):
        p.error('--agent-file requires configure or install/upgrade with --config')
    private_args = ['--agent-file',str(a.agent_file)] if a.agent_file else []
    if a.search_file:
        if a.action != 'configure' or a.agent_file or a.config:
            p.error('--search-file requires configure without --config or --agent-file')
        private_args = ['--search-file', str(a.search_file)]
    a.command = diagnose_command(p, a.command)
    default_build = a.build is None
    if a.build is None:
        folder = dict(zip(BOARDS, ('build-dualeye', 'build-audio', 'build-core')))
        a.build = ROOT/'firmware'/folder[a.board]
    os.umask(0o077)
    if a.action=='backup':
        if not a.backup:p.error('--backup must name a new private backup directory')
        if a.backup.exists():p.error('Choose a new backup directory')
        if a.dry_run:print('Backup destination validated; no device accessed.');return
        release_monitor(a.port);a.backup.mkdir(parents=True,mode=0o700)
        raw=a.backup/'factory-full.bin'
        esptool(a.port,'read_flash','0x0',hex(FLASH_SIZE),raw,'--no-progress')
        if raw.stat().st_size!=FLASH_SIZE:raise ValueError('Incomplete backup')
        esptool(a.port,'verify_flash','0x0',raw)
        raw.chmod(0o600)
        (a.backup/'manifest.json').write_text(json.dumps({'full_backup_sha256':hashlib.sha256(raw.read_bytes()).hexdigest(),'bytes':FLASH_SIZE},indent=2)+'\n')
        print('Full Flash backup saved and verified. It contains private data; keep it outside Git.')
        return
    if a.action == 'diagnose':
        if not a.dry_run:
            monitor = registered_socket(a.port)
            if monitor:
                result=monitor_command(monitor,a.command)
                print('Command queued. Read the receipt in the running monitor.')
                if a.command == 'status':
                    last = result.get('status', {})
                    print(json.dumps({key: last[key] for key in ('device', 'extensions') if key in last}, indent=2))
            else:
                serial_command(a.port, a.command, wait_seconds(a.command))
        return
    backup = None
    if a.action in ('install', 'restore'):
        if not a.backup:
            p.error('A verified private factory backup folder is required')
        backup = checked_backup(a.backup)
    if a.action == 'restore':
        if a.dry_run:
            print('Full 16 MiB recovery backup validated; no device accessed.')
            return
        release_monitor(a.port)
        guard_older_image(a.port, backup)
        write(a.port, [(0, backup)], keep_download=True)
        esptool(a.port, '--before', 'no_reset', 'verify_flash', '0x0', backup)
        print('All 16 MiB restored and verified against the factory backup.')
        return
    if a.search_file:
        from configure import search_patch
        search_patch(a.search_file)
    elif a.action == 'configure' and a.agent_file and not a.config:
        from configure import agent_patch
        agent_patch(a.agent_file)
    elif a.action == 'configure' or a.config or (a.action == 'install' and a.board == DEFAULT_BOARD):
        from configure import with_agent_file
        if not a.config:p.error('Private --config is required')
        with_agent_file(json.loads(a.config.read_text()),a.agent_file,for_usb=True)
    if a.action=='configure':
        if a.dry_run:print('Private configuration validated; no device accessed.');return
        release_monitor(a.port)
        config_args = ['--config',str(a.config)] if a.config else []
        subprocess.run([sys.executable,str(ROOT/'tools/local-agent-usb.py'),'--port',a.port,'provision',*config_args,*private_args],check=True)
        subprocess.run([sys.executable,str(ROOT/'tools/local-agent-usb.py'),'--port',a.port,'reboot'],check=True)
        return
    files,table=build_files(a.build, a.board)
    if default_build and a.board == ROUND_BOARD:
        if (a.build/'pikoo.bin.identity').read_text().split()[0] == "QVGA":
            raise ValueError("Select the QVGA trial explicitly with --build")
        if set(build_marker(a.build, a.board)['extensions']) != set(load_profile(a.board)['extensions']):
            raise ValueError('Default upgrade requires the full K1 Live profile')
    if a.action=='migrate-layout':
        validate_layout(table)
        if not a.backup or a.backup.exists() or a.config:
            p.error('Migration requires a new private --backup directory and no configuration changes')
    if a.dry_run:
        print('Build, image ranges, partition layout and private inputs validated; no device accessed.')
        return
    release_monitor(a.port)
    if a.action in ('upgrade','migrate-layout'):
        boards = {
            match.group(1) for line in serial_response(a.port, 'status')
            if (match := re.search(r'diag: board=(\S+)', line))
        }
        if boards != {a.board}:
            raise ValueError('Running board did not match the requested target. Use the backed-up install flow.')
    if a.action=='migrate-layout':
        migrate(a.port, a.backup, table, files, a.board)
        return
    # Both operations inspect the device layout first. Installation also proves
    # the current device matches its backup, before overwriting any sectors.
    with tempfile.TemporaryDirectory(prefix='pikoo-usb-') as tmp:
        current = Path(tmp)/'table.bin'
        esptool(a.port, '--after', 'no_reset', 'read_flash', '0x8000', '0x1000', current, '--no-progress')
        current_table = current.read_bytes()
        actual = (installation_layout(current_table, backup) if a.action == 'install'
                  else partitions(current_table))
        if a.action == 'upgrade':
            if actual != table:
                raise ValueError('Device partition layout differs. Check migrate-layout for an existing Pikoo.')
            application = [(offset, f) for offset, f in files if offset == table['factory']['offset']]
            if len(application) != 1 or application[0][1].stat().st_size > table['factory']['size']:
                raise ValueError('Invalid application image')
            write(a.port, application)
        else:
            if 'agent_data' in actual and actual != table:
                raise ValueError('Existing Pikoo data requires migrate-layout or a matching application')
            esptool(a.port, '--before', 'no_reset', '--after', 'no_reset', 'verify_flash', '0x0', backup)
            write(a.port,files)
    if a.config:
        subprocess.run([sys.executable,str(ROOT/'tools/local-agent-usb.py'),'--port',a.port,'provision','--config',str(a.config),*private_args],check=True)
        subprocess.run([sys.executable,str(ROOT/'tools/local-agent-usb.py'),'--port',a.port,'reboot'],check=True)
    print('Pikoo restarted. Run diagnose to inspect startup without exposing credentials.')


if __name__ == '__main__':
    try:
        main()
    except (ValueError, RuntimeError, OSError) as e:
        raise SystemExit(str(e))
