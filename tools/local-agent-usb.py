#!/usr/bin/env python3
"""Provision or transfer Pikoo's single-device state over USB serial."""
import argparse
import base64
import getpass
import json
import os
from pathlib import Path
import time

import serial
from usb_serial import ConsoleSerial

MAX_SNAPSHOT = 48 * 1024
SNAPSHOT = b"PIKOO_AGENT_SNAPSHOT "


def wait_for(port, prefix, seconds=15):
    deadline = time.monotonic() + seconds
    # read_until may return a partial line at each serial timeout. A healthy
    # device can need several timeouts to transfer the largest v2 snapshot.
    limit = MAX_SNAPSHOT + len(SNAPSHOT) + 64
    pending = bytearray()
    while time.monotonic() < deadline:
        pending.extend(port.read_until(size=limit-len(pending)))
        if not pending.endswith(b"\n"):
            if len(pending) >= limit:
                raise SystemExit("USB reply exceeds snapshot limit")
            continue
        line = bytes(pending)
        pending.clear()
        if prefix in line:
            return line.split(prefix, 1)[1].strip()
        if b"agent usb result=rejected" in line:
            raise SystemExit("Device rejected the operation. Check firmware, muted state and NVS.")
    raise SystemExit("Timed out waiting for the device. Close other USB monitors and retry.")


def export_bytes(data, legacy=False):
    try:
        snapshot = json.loads(data)
    except (ValueError, UnicodeError):
        raise SystemExit("Incomplete or invalid family snapshot") from None
    if not isinstance(snapshot, dict) or snapshot.get("version") != 2:
        raise SystemExit("Expected a v2 family snapshot")
    if legacy:
        for key in ('episodes', 'memory_auto'):
            snapshot.pop(key, None)
        snapshot['history'] = []
        return json.dumps(snapshot, ensure_ascii=False, separators=(',', ':')).encode()
    return data


def provision(config, agent_file=None):
    from configure import with_agent_file, prompt_config
    value=with_agent_file(json.loads(config.read_text()) if config else prompt_config(), agent_file)
    return json.dumps(value,ensure_ascii=False,separators=(",",":")).encode()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, help="USB serial device")
    parser.add_argument("operation", choices=("provision", "import", "recover", "export", "forget", "reboot"))
    parser.add_argument("file", type=Path, nargs="?")
    parser.add_argument("--config",type=Path,help="Private versioned configuration for provision")
    parser.add_argument("--agent-file",type=Path,help="Private AGENT.md for provision")
    parser.add_argument("--legacy",action="store_true",help="Export explicit records and lists for older v2 firmware")
    args = parser.parse_args()
    if args.legacy and args.operation != "export":
        parser.error("--legacy requires export")
    if args.agent_file and args.operation != "provision":
        parser.error("--agent-file requires provision")
    if (args.operation in ("import", "recover", "export")) != (args.file is not None):
        parser.error("provide a private snapshot for import, recover or export")
    if args.operation == "export" and args.file.exists():
        parser.error("choose a new output file")
    if args.operation == "provision":
        payload = provision(args.config, args.agent_file)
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
        device.write(f"agent {args.operation}\n".encode())
        if payload is not None:
            wait_for(device, b"agent usb ready")
            for index in range(0, len(payload), 128):
                device.write(payload[index:index + 128])
                time.sleep(.02)
            device.write(b"\n")
        if args.operation == "export":
            data = export_bytes(wait_for(device, SNAPSHOT), args.legacy)
            fd = os.open(args.file, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
            with os.fdopen(fd, "wb") as output:
                output.write(data + b"\n")
            print("Snapshot saved. The device is muted.")
        elif args.operation == "reboot":
            wait_for(device, b"agent usb result=ok_reboot")
            print("Device reboot requested.")
        else:
            wait_for(device, b"agent usb result=ok_reboot")
            print("Saved. Reboot the device to apply the change.")


if __name__ == "__main__":
    main()
