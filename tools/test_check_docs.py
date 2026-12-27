# SPDX-License-Identifier: Apache-2.0
"""Negative documentation fixtures. Only in-memory copies are edited."""
import unittest

import check_docs


class ManualChecks(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.docs = check_docs.tracked()

    def reject(self, path, old, new, reason):
        docs = self.docs.copy()
        if old is None:
            del docs[path]
        else:
            self.assertIn(old, docs[path])
            docs[path] = docs[path].replace(old, new, 1)
        issues, _ = check_docs.audit(docs)
        self.assertTrue(any(reason in issue for issue in issues), issues)

    def test_missing_translation(self):
        self.reject("docs/usb.zh-CN.md", None, "", "missing translation")

    def test_stale_release_tag(self):
        self.reject("README.md", "releases/tag/v", "releases/tag/old-v", "release tag differs")

    def test_mismatched_release_archive(self):
        self.reject("docs/quick-install.md", "ZIP=pikoo-", "ZIP=other-", "archive name differs")

    def test_missing_live_receipt(self):
        self.reject("docs/usb.md", "`rtc_usage_final`", "`rtc_billed`", "missing Live counter")

    def test_wrong_download_tag(self):
        self.reject("docs/README.zh-CN.md", "/releases/tag/v3.", "/releases/tag/v0.", "stale public version")

    def test_wrong_install_directory(self):
        self.reject("docs/quick-install.zh-CN.md", "cd pikoo-", "cd other-", "shell instructions differ")

    def test_wrong_chinese_anchor(self):
        self.reject("docs/usb.zh-CN.md", "(README.zh-CN.md)", "(README.zh-CN.md#不存在)", "missing anchor")

    def test_broken_image(self):
        self.reject("docs/usb.md", "# USB", "![error](nonexistent-fixture.jpg)\n# USB", "missing local file")

    def test_missing_scripts_in_examples(self):
        errors = []
        check_docs.markdown("doc.md", "`bash tools/missing.sh`\n```sh\npython3 training/gone.py\n```", errors)
        self.assertEqual(errors, ["doc.md:1 missing script tools/missing.sh",
                                  "doc.md:3 missing script training/gone.py"])

    def test_stability_subcommand(self):
        self.reject("docs/stability.zh-CN.md", "audit camera-chat", "audit no-such-mode",
                    "invalid stability command")

    def test_stale_action_and_option(self):
        self.reject("docs/storage.md", "device.py migrate-layout", "device.py old-layout", "unknown operation")
        self.reject("docs/storage.md", "--build ", "--old-build ", "unknown flags")

    def test_runtime_coverage(self):
        self.reject("docs/usb.md", "`heap status`", "", "missing command heap status")

    def test_stale_usb_command(self):
        self.reject("docs/usb.md", "`memory check`", "`memory verify`", "unknown USB command")

    def test_dry_run_and_warning(self):
        self.reject("docs/storage.md", "--dry-run\n", "\n", "must use --dry-run")
        self.reject("docs/usb.zh-CN.md", "覆盖数据", "", "missing prior warning")

    def test_block_parser(self):
        errors = []
        ids, links, _ = check_docs.markdown(
            "doc.md", "# A\n# A\n## 测试\n```mermaid\n[hidden](bad.md)\n", errors)
        self.assertEqual(ids, {"a", "a-1", "测试"})
        self.assertFalse(links)
        self.assertIn("unclosed mermaid", errors[0])

    def test_source_drift(self):
        self.reject("docs/storage.md", "`page_size=4096`", "`page_size=8192`", "SQLite setting")
        self.reject("docs/storage.zh-CN.md", "`agent_memory` |", "`agent_db` |", "partition details")
        self.reject("firmware/plugins/README.md", "`memory_save`", "`fake_tool`", "tool ownership")

    def test_call_moments(self):
        self.reject("docs/audio-board.zh-CN.md", "短按 K2 | 短按 K3", "短按 K3 | 短按 K2", "control table")
        self.reject("docs/audio-board.md", "Save one frame locally", "Toggle video", "control table")
        self.reject("docs/stability.md", "pikoo-k1-qvga-v2", "pikoo-k1-live-v2", "video profiles")
        self.reject("docs/storage.zh-CN.md", "PIKOO4-SHA256", "PIKOO3-SHA256", "backup header")

    def test_bilingual_runtime_limits(self):
        self.reject("docs/camera.zh-CN.md", "20 秒无交流", "999 秒无交流", "idle policy")
        self.reject("docs/storage.md", "within a 128 KiB", "within a 999 KiB", "queue budget")
        self.reject("docs/dualeye.zh-CN.md", "20 秒空闲计时", "987 秒空闲计时", "idle policy")
        self.reject("docs/dualeye.md", "after 60 seconds", "after 987 seconds", "idle policy")
        self.reject("docs/conversation-lifecycle.zh-CN.md", "计时 20 秒", "计时 987 秒", "idle policy")
        self.reject("docs/conversation-lifecycle.zh-CN.md", "约 1.5 秒", "约 1 秒", "idle policy")
        self.reject("docs/conversation-lifecycle.md", "About 1.5 s", "About 3 s", "idle policy")

    def test_typo_in_board(self):
        self.reject("docs/storage.md", "--board waveshare-audio-v1.1", "--board wave-audio", "unknown board")

    def test_parity(self):
        self.reject("docs/usb.md", "`volume -24`", "`volume -27`", "command tables differ")


if __name__ == "__main__":
    unittest.main()
