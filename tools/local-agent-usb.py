#!/usr/bin/env python3
"""Provision or transfer Pikoo's single-device state over USB serial."""
import argparse
import base64
import hashlib
import json
import os
from pathlib import Path
import time

from usb_serial import ConsoleSerial

MAX_SNAPSHOT = 48 * 1024
SNAPSHOT = b"PIKOO_AGENT_SNAPSHOT "


COMMIT_WAIT = 75  # 60 s worker deadline plus USB transport and reboot margin
UNKNOWN = ("Commit outcome unknown. Do not replay the write. Let the device finish, "
           "reconnect and verify memory check --deep and memory status counts first.")


def wait_for(port, prefix, seconds=15, *, committing=False):
    deadline = time.monotonic() + seconds
    # read_until may return a partial line at each serial timeout. A healthy
    # device can need several timeouts to transfer the largest v2 snapshot.
    limit = MAX_SNAPSHOT + len(SNAPSHOT) + 64
    pending = bytearray()
    while time.monotonic() < deadline:
        try:
            pending.extend(port.read_until(size=limit-len(pending)))
        except OSError as exc:
            if committing:
                raise SystemExit(UNKNOWN) from exc
            raise
        if not pending.endswith(b"\n"):
            if len(pending) >= limit:
                raise SystemExit(UNKNOWN if committing else "USB reply exceeds snapshot limit")
            continue
        line = bytes(pending)
        pending.clear()
        if isinstance(prefix, tuple):
            for marker in prefix:
                if line.startswith(marker):
                    return marker, line[len(marker):].strip()
        elif prefix in line:
            return line.split(prefix, 1)[1].strip()
        if b"agent usb result=uncertain" in line:
            raise SystemExit(UNKNOWN)
        if b"agent usb result=rejected" in line:
            raise SystemExit("Device rejected the operation. Check firmware, muted state and NVS.")
    if committing:
        raise SystemExit(UNKNOWN)
    raise SystemExit("Timed out waiting for the device. Close other USB monitors and retry.")


def export_bytes(data, legacy=False):
    try:
        snapshot = json.loads(data)
    except (ValueError, UnicodeError):
        raise SystemExit("Incomplete or invalid family snapshot") from None
    if not isinstance(snapshot, dict) or snapshot.get("version") != 2:
        raise SystemExit("Expected a v2 family snapshot")
    if legacy or snapshot.get("history"):
        for key in (('episodes', 'memory_auto') if legacy else ()):
            snapshot.pop(key, None)
        snapshot['history'] = []
        return json.dumps(snapshot, ensure_ascii=False, separators=(',', ':')).encode()
    return data


def provision(config, agent_file=None, search_file=None):
    from configure import agent_patch, search_patch, with_agent_file, prompt_config
    if search_file:
        if agent_file or config:
            raise ValueError("Search updates must be sent separately")
        value = search_patch(search_file)
    elif agent_file and not config:
        value = agent_patch(agent_file)
    else:
        value = with_agent_file(json.loads(config.read_text()) if config else prompt_config(),
                                agent_file, for_usb=True)
    return json.dumps(value,ensure_ascii=False,separators=(",",":")).encode()


MAX_DATABASE = 2 * 1024 * 1024
TRANSFER = b"PIKOO_TRANSFER "


def transfer(port, command):
    committing = command == b"memory commit"
    try:
        port.write(command + b"\n")
    except OSError as exc:
        if committing:
            raise SystemExit(UNKNOWN) from exc
        raise
    result = wait_for(port, TRANSFER, COMMIT_WAIT, committing=committing)
    if result == b"uncertain":
        raise SystemExit(UNKNOWN)
    if result == b"error":
        raise SystemExit("USB memory transfer failed. Database not confirmed.")
    return result


def decode_backup(data, legacy=False):
    head, sep, body = data.partition(b"\n")
    version = body.partition(b"\n")[0]
    if not sep or version not in (b"PIKOO3", b"PIKOO4") or not head.startswith(version+b"-SHA256 "):
        raise SystemExit("Invalid memory backup")
    if len(body)>MAX_DATABASE or hashlib.sha256(body).hexdigest().encode()!=head[len(version)+8:]:
        raise SystemExit("Memory backup checksum or size mismatch")
    if not body.endswith(b"\n") or len(body.split(b"\n", 2)) < 3:
        raise SystemExit("Incomplete memory backup")
    if not legacy:
        return body
    lines=body.splitlines()
    obj=json.loads(lines[1])
    for item in lines[2:]:
        row=json.loads(item)
        if "episode_id" in row or "id" not in row:
            raise SystemExit("Photo links cannot be downgraded. Keep the native backup.")
        obj.setdefault('episodes' if row['id'].startswith('ep_') else 'memory',[]).append(row)
    old=json.dumps(obj,ensure_ascii=False,separators=(',',':')).encode()
    if (len(old)>MAX_SNAPSHOT or len(obj['memory'])>128 or len(obj.get('episodes',[]))>32
            or any('photo_uid' in e or e.get('type') not in ('story','game','lesson','promise','idea','topic') for e in obj.get('episodes',[]))):
        raise SystemExit("A lossless v2 export is impossible. Use the native backup.")
    return old


def backup_v3(data):
    """Native v3 and v4 use identical metadata and parent rows."""
    raw = decode_backup(data)
    rows = raw.splitlines()
    if not isinstance(json.loads(rows[1]), dict):
        raise SystemExit("Invalid native memory metadata")
    for line in rows[2:]:
        row = json.loads(line)
        if not isinstance(row, dict) or "episode_id" in row or not row.get("id"):
            raise SystemExit("Photo links cannot be downgraded. Keep the native backup.")
    payload = b"PIKOO3\n" + raw.split(b"\n", 1)[1]
    return b"PIKOO3-SHA256 " + hashlib.sha256(payload).hexdigest().encode() + b"\n" + payload


def download(port, legacy):
    # agent export exists on both firmware generations. A v2 device returns
    # a single snapshot and a v3/v4 device only sends an envelope at first.
    port.write(b"agent export\n")
    prefix, payload = wait_for(port, (SNAPSHOT, TRANSFER), 75)
    if prefix == SNAPSHOT:
        return export_bytes(payload, legacy) + b"\n"
    meta = payload.split()
    if len(meta)!=3 or meta[0]!=b"begin" or not 0<int(meta[1])<=MAX_DATABASE:
        raise SystemExit("Invalid database transfer header")
    data=bytearray()
    try:
        while len(data)<int(meta[1]):
            index=str(len(data)).encode()
            offset,chunk=transfer(port,b"memory part "+index).split()
            part=base64.b64decode(chunk,validate=True)
            if offset!=index or not part or len(part)>192:
                raise SystemExit("Bad USB memory chunk")
            data.extend(part)
    finally:
        transfer(port,b"memory close")
    if len(data) != int(meta[1]):
        raise SystemExit("Wrong database transfer length")
    result=bytes(data[:6])+b"-SHA256 "+meta[2]+b"\n"+data
    raw=decode_backup(result,legacy)
    return raw if legacy else result


def upload(port, raw):
    header=f"memory restore {len(raw)} {hashlib.sha256(raw).hexdigest()}".encode()
    if transfer(port,header)!=b"ready":
        raise SystemExit("Memory restore refused")
    for pos in range(0,len(raw),128):
        part=raw[pos:pos+128]
        ack=transfer(port,f"memory data {pos} ".encode()+base64.b64encode(part))
        if ack!=str(pos+len(part)).encode():
            raise SystemExit("Memory restore interrupted")
    if transfer(port,b"memory commit")!=b"restored_reboot":
        raise SystemExit("Restore not confirmed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, help="USB serial device")
    parser.add_argument("operation", choices=("provision", "import", "recover", "restore", "export", "forget", "reboot"))
    parser.add_argument("file", type=Path, nargs="?")
    parser.add_argument("--config",type=Path,help="Private versioned configuration for provision")
    parser.add_argument("--agent-file",type=Path,help="Private AGENT.md for provision")
    parser.add_argument("--search-file", type=Path, help="Private search-only JSON for provision")
    formats = parser.add_mutually_exclusive_group()
    formats.add_argument("--v3",action="store_true",help="Native v3 backup, only if no photo links exist")
    formats.add_argument("--legacy",action="store_true",help="Export explicit records and lists for older v2 firmware")
    args = parser.parse_args()
    if args.v3 and args.operation != "export":
        parser.error("--v3 requires export")
    if args.legacy and args.operation != "export":
        parser.error("--legacy requires export")
    if args.agent_file and args.operation != "provision":
        parser.error("--agent-file requires provision")
    if args.search_file and (args.operation != "provision" or args.config or args.agent_file):
        parser.error("--search-file requires provision without other settings")
    if (args.operation in ("import", "recover", "restore", "export")) != (args.file is not None):
        parser.error("provide a private snapshot for import, recover or export")
    if args.operation == "export" and args.file.exists():
        parser.error("choose a new output file")
    if args.operation == "provision":
        payload = provision(args.config, args.agent_file, args.search_file)
    elif args.operation=="restore":
        with args.file.open("rb") as source:
            payload=decode_backup(source.read(MAX_DATABASE+256))
    elif args.operation in ("import", "recover"):
        with args.file.open("rb") as source:
            data = source.read(2 * MAX_SNAPSHOT + 1)
        if len(data) > 2 * MAX_SNAPSHOT:
            parser.error("snapshot is too large")
        try:
            snapshot = json.loads(data)
        except (ValueError, UnicodeError):
            parser.error("invalid snapshot JSON")
        if not isinstance(snapshot, dict) or snapshot.get("version") != 2:
            parser.error("expected a v2 family snapshot")
        payload = json.dumps(snapshot, ensure_ascii=False, separators=(",", ":")).encode()
        if len(payload) > MAX_SNAPSHOT:
            parser.error("snapshot is too large")
    else:
        payload = None

    device = ConsoleSerial(port=None, baudrate=115200, timeout=1, write_timeout=10)
    device.dtr = False
    device.rts = False
    device.port = args.port
    with device:
        device.reset_input_buffer()
        deadline = time.monotonic() + 25
        next_request = 0.0
        while True:
            if time.monotonic() >= next_request:
                device.write(b"\nmute\nstatus\n")
                next_request = time.monotonic() + .5
            line = device.read_until(size=8192)
            if b"diag: board=" in line and b"muted=1 " in line and b"upload=0 " in line and b"state=5 " in line:
                break
            if time.monotonic() >= deadline:
                raise SystemExit("Device did not reach muted standby before USB transfer.")
        if args.operation=="restore":
            upload(device,payload)
            print("Backup verified and committed. Device restarting.")
            return
        if args.operation == "export":
            data = download(device, args.legacy)
            if args.v3:
                data = backup_v3(data)
            fd = os.open(args.file, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
            with os.fdopen(fd,"wb") as output:
                output.write(data)
                output.flush()
                os.fsync(fd)
            if args.file.read_bytes() != data:
                raise SystemExit("Could not verify private export")
            print("Private memory backup saved. The device is muted.")
            return
        device.write(f"agent {args.operation}\n".encode())
        if payload is not None:
            wait_for(device, b"agent usb ready")
            for index in range(0, len(payload), 128):
                device.write(payload[index:index + 128])
                time.sleep(.02)
            try:
                device.write(b"\n")
            except OSError as exc:
                if args.operation in ("import", "recover"):
                    raise SystemExit(UNKNOWN) from exc
                raise
        committing = args.operation in ("import", "recover")
        wait_for(device, b"agent usb result=ok_reboot",
                 COMMIT_WAIT if committing else 15, committing=committing)
        if committing or args.operation == "reboot":
            print("Device reboot requested.")
        else:
            print("Saved. Reboot the device to apply the change.")


if __name__ == "__main__":
    main()
