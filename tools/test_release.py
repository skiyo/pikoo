# SPDX-License-Identifier: Apache-2.0
"""Release safety fixtures. No USB, personal settings, network or ESP-IDF."""
import contextlib
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import stat
import tempfile
import unittest
from unittest.mock import patch
import zipfile

import configure
import device
from hardware_profiles import load_profile
from wake_distribution import check_image, BUILTIN_SHA256

spec = importlib.util.spec_from_file_location("archive", Path(__file__).with_name("check-package.py"))
archive = importlib.util.module_from_spec(spec)
spec.loader.exec_module(archive)


class ReleaseTests(unittest.TestCase):
    def test_detector_free_standard_profile_only(self):
        board = device.ROUND_BOARD
        extensions = [e for e in load_profile(board)["extensions"] if e != "wake"]
        app = b"pikoo-k1-live-v2\0rtc_sharing\0video link\0mode gain_db with value -6."
        self.assertFalse(check_image(board, extensions, app, no_wake=True)["wake_included"])
        for mismatch in (b"TFL3", BUILTIN_SHA256.encode(), b"pikoo-k1-qvga-v2\0"):
            with self.assertRaises(ValueError):
                check_image(board, extensions, app + mismatch, no_wake=True)
        for opts in (extensions + ["wake"], ["camera", "audio"]):
            with self.assertRaises(ValueError):
                check_image(board, opts, app, no_wake=True)
        with self.assertRaises(ValueError):
            check_image(board, extensions, app)

    def test_empty_partition_table_does_not_prove_an_empty_device(self):
        with tempfile.TemporaryDirectory() as d:
            image = Path(d) / "factory-full.bin"
            erased = b"\xff" * 4096
            image.write_bytes(erased)
            with self.assertRaises(ValueError):
                device.installation_layout(erased, image)
            image.write_bytes(erased * (device.FLASH_SIZE // len(erased)))
            self.assertEqual(device.installation_layout(erased, image), {})
            for pos in (0, 0xA20000, device.FLASH_SIZE-1):
                with image.open("r+b") as inp:
                    inp.seek(pos)
                    inp.write(b"\0")
                    inp.flush()
                    with self.assertRaises(ValueError):
                        device.installation_layout(erased, image)
                    inp.seek(pos)
                    inp.write(b"\xff")

    def test_real_install_must_verify_whole_backup_before_any_write(self):
        with tempfile.TemporaryDirectory() as d:
            folder = Path(d)
            image = folder / "factory-full.bin"
            image.write_bytes(b"\xff" * device.FLASH_SIZE)
            (folder / "manifest.json").write_text(json.dumps(
                {"full_backup_sha256": hashlib.sha256(image.read_bytes()).hexdigest()}))
            calls = []

            def fail_verification(port, *args):
                self.assertEqual(port, "unused")
                if "read_flash" in args:
                    args[-2].write_bytes(b"\xff" * 4096)
                    calls.append("read")
                else:
                    self.assertIn("verify_flash", args)
                    self.assertEqual(args[-1], image)
                    calls.append("verify")
                    raise RuntimeError("mismatch")

            with patch("sys.argv", ["device.py", "install", "--board", device.ROUND_BOARD,
                                   "--port", "unused", "--build", ".", "--backup", d]), \
                    patch.object(device, "release_monitor"), \
                    patch.object(device, "build_files", return_value=([], {})), \
                    patch.object(device, "esptool", side_effect=fail_verification), \
                    patch.object(device, "write") as write:
                with self.assertRaisesRegex(RuntimeError, "mismatch"):
                    device.main()
                write.assert_not_called()
            self.assertEqual(calls, ["read", "verify"])

    def test_unsafe_or_changed_zip(self):
        for path in ("../device.json", "device.json", "licenses/../NOTICE",
                     "/LICENSE", "licenses/card\\key/NOTICE", "tools/hidden.py", "pikoo.nvs.bin"):
            with self.subTest(name=path), io.BytesIO() as data:
                with zipfile.ZipFile(data, "w") as z:
                    item = zipfile.ZipInfo(path)
                    item.external_attr = (stat.S_IFREG | 0o644) << 16
                    z.writestr(item, b"fixture")
                with self.assertRaisesRegex(ValueError, "entry"):
                    archive.contents(data)
        with io.BytesIO() as data:
            with zipfile.ZipFile(data, "w") as z:
                for path in archive.REQUIRED:
                    item = zipfile.ZipInfo(path)
                    item.external_attr = (stat.S_IFREG | 0o644) << 16
                    z.writestr(item, b"modified")
            with self.assertRaisesRegex(ValueError, "checksums"):
                archive.contents(data)

    def test_video_wizard_and_example_validate_without_printing_secrets(self):
        sample = json.loads((device.ROOT / "examples/device.video.example.json").read_text())
        configure.validate(sample)
        dialog = ["example", "zh-CN", sample["live"]["url"], sample["live"]["model"],
                  "", "", "https://proxy.example.com"]
        output = io.StringIO()
        with patch("builtins.input", side_effect=dialog), \
                patch("getpass.getpass", side_effect=["test-password", "test-credential", "dGVzdDph"]), \
                contextlib.redirect_stdout(output):
            result = configure.prompt_config("zh-CN")
        self.assertEqual(result["network"]["proxy_url"], sample["network"]["proxy_url"])
        self.assertEqual(result["network"]["proxy_basic"], "dGVzdDph")
        self.assertEqual(output.getvalue(), "")
