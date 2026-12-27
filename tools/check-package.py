#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Reopen a public Audio Board ZIP and validate it against this Git checkout."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import stat
import subprocess
import tempfile
import zipfile

from device import ROOT, ROUND_BOARD, build_files, build_marker, validate_layout
from wake_distribution import check_no_wake, verify

IMAGES = {
    0: "bootloader/bootloader.bin",
    0x8000: "partition_table/partition-table.bin",
    0x20000: "pikoo.bin",
    0x620000: "srmodels/srmodels.bin",
}
COPIES = {
    "VERSION", "LICENSE", "NOTICE", "examples/AGENT.example.md",
    "examples/device.example.json", "examples/device.video.example.json",
    "tools/device.py", "tools/usb_serial.py", "tools/configure.py",
    "tools/monitor_control.py", "tools/local-agent-usb.py", "tools/hardware_profiles.py",
    *(p.relative_to(ROOT).as_posix() for p in (ROOT / "firmware/boards").glob("*.json")),
}
REQUIRED = COPIES | set(IMAGES.values()) | {
    "README.md", "README.zh-CN.md", "THIRD_PARTY.md", "THIRD_PARTY.zh-CN.md",
    "SHA256SUMS", "release-manifest.json", "requirements.txt", "pikoo.bin.identity",
    "pikoo-dependencies.lock", "project_description.json", "flasher_args.json",
    "pikoo-board.json", "licenses/esp-idf/LICENSE", "licenses/unifont/LICENSE-OFL.txt",
    "licenses/unifont/NOTICE.txt", "licenses/espressif__esp_peer/LICENSE",
    "licenses/espressif__esp_h264/openh264_inc/NOTICE",
    "licenses/espressif__esp_h264/tinyh264_inc/NOTICE",
    "licenses/espressif__esp_libsrtp/LICENSE",
}
PRIVATE = re.compile(rb"-----BEGIN [A-Z ]*PRIVATE KEY-----\s+[a-zA-Z0-9+/]{32}|"
                     rb"(?:/Users/|[A-Z]:\\Users\\)[\w.-]+[/\\]|"
                     rb"\bsk-(?:proj-)?[A-Za-z0-9_-]{28,}")


def contents(package):
    files = {}
    with zipfile.ZipFile(package) as z:
        entries = z.infolist()
        if len(entries) > 1024 or sum(i.file_size for i in entries) > 32 * 1024**2:
            raise ValueError("Unreasonable ZIP size")
        for entry in entries:
            name = entry.filename
            if (name in files or not stat.S_ISREG(entry.external_attr >> 16)
                    or "\\" in name or ":" in name or name.startswith("/")
                    or any(p in ("", ".", "..") for p in name.split("/"))):
                raise ValueError("Unsafe or duplicate ZIP entry")
            if name not in REQUIRED and not (
                name.startswith("licenses/") and
                Path(name).stem.lower() in ("license", "licenses", "copying", "notice", "license-ofl")
            ):
                raise ValueError("Unapproved ZIP entry")
            data = z.read(entry)
            if PRIVATE.search(data):
                raise ValueError("Potential private material in " + name)
            files[name] = data
    if missing := REQUIRED - files.keys():
        raise ValueError(f"Missing files: {sorted(missing)}")
    checksums = files.pop("SHA256SUMS")
    expected = "".join(
        f"{hashlib.sha256(data).hexdigest()}  {name}\n"
        for name, data in sorted(files.items())
    )
    if expected.encode() != checksums:
        raise ValueError("ZIP checksums or file list differ")
    for name in COPIES:
        if files[name] != (ROOT / name).read_bytes():
            raise ValueError(f"Packaged file differs from checkout: {name}")
    for name in IMAGES.values():
        check_no_wake(files[name])
    if files[IMAGES[0x620000]] != bytes(4):
        raise ValueError("Expected empty speech model partition")
    return files


def check(package):
    files = contents(package)
    commit = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    version = files["VERSION"].decode().strip()
    manifest = json.loads(files["release-manifest.json"])
    expected = dict(version=version, source_commit=commit, nvs_included=False,
                    hardware_verification="pending", wake_included=False)
    # Never execute scripts from the archive. Use the reviewed checkout.
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp).resolve()
        for name, data in files.items():
            dest = root / name
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(data)
        images, table = build_files(root, ROUND_BOARD)
        validate_layout(table)
        if (len(images) != len(IMAGES) or
                {n: p.relative_to(root).as_posix() for n, p in images} != IMAGES):
            raise ValueError("Unexpected flash image set")
        expected.update(build_marker(root, ROUND_BOARD))
        expected.update(verify(root, ROUND_BOARD, no_wake=True))
    if any(manifest.get(k) != v for k, v in expected.items()):
        raise ValueError("ZIP manifest does not match firmware and checkout")
    app = files["pikoo.bin"]
    if (app[32:36] != bytes.fromhex("3254cdab") or
            app[48:80].split(b"\0")[0] != version.encode() or
            app[80:112].split(b"\0")[0] != b"pikoo"):
        raise ValueError("Firmware identity mismatch")
    for name in ("README.md", "README.zh-CN.md", "THIRD_PARTY.md", "THIRD_PARTY.zh-CN.md"):
        for target in re.findall(r"\]\(([^)]+)\)", files[name].decode()):
            if not target.startswith(("https://", "http://", "#")) and target not in files:
                raise ValueError(f"Unresolved ZIP link: {name} -> {target}")
    return {"version": version, "commit": commit, "app_bytes": len(app),
            "files": len(files) + 1, "sha256": hashlib.sha256(package.read_bytes()).hexdigest()}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("package", type=Path)
    print(json.dumps(check(parser.parse_args().package), indent=2))
