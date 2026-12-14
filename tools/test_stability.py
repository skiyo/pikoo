import json
import unittest

from stability import audit, extract, FIELDS, PREFIX, SETUPS, SOURCES


def standby(**extra):
    row = dict.fromkeys(FIELDS, 0)
    row.update(boot_id=1, board_id="waveshare-audio-v1.1", setup="both", display_present=True,
               interaction="standby", microphone_mode="local_wake", session_progress=True,
               last_disconnect_reason="none", wake_source="keyword", elapsed_ms=0,
               wake_test=False)
    row.update(extra)
    return row


def chat(**extra):
    return standby(interaction="chat", greeting_audio_received=True, uploading=True,
                   live_open=True, microphone_mode="live", **extra)


class Stability(unittest.TestCase):
    def test_allowlist(self):
        raw = standby(sensitive="private", wake_trace="private")
        entry = extract(PREFIX + json.dumps(raw).encode(), "screen")
        self.assertEqual(set(entry), FIELDS | {"setup"})
        self.assertNotIn("private", str(entry))
        self.assertIsNone(extract(b"PIKOO_AGENT_SNAPSHOT private", "both"))
        self.assertIsNone(extract(PREFIX + b"{", "both"))

    def test_matrix_unique_boot_and_session(self):
        rows = []
        for setup in SETUPS:
            for source in SOURCES:
                for _ in range(10):
                    rows.append(chat(boot_id=1+len(rows), session_id=1, wake_source=source,
                                     setup=setup, display_present=setup in ("both", "screen")))
        self.assertTrue(audit(rows, "matrix")["passed"])
        self.assertFalse(audit(rows[:-1] + [rows[0]], "matrix")["passed"])
        rows[-1]["camera_confirmed_requests"] = 1
        self.assertFalse(audit(rows, "matrix")["passed"])

    def test_cycles_require_return_to_standby(self):
        rows = [entry for i in range(1, 201) for entry in (
            chat(session_id=i), standby(session_id=i, last_disconnect_reason="K2_exit"))]
        self.assertTrue(audit(rows, "cycles")["passed"])
        self.assertFalse(audit(rows[:-1], "cycles")["passed"])
        self.assertFalse(audit(rows[:198] + rows[200:], "cycles")["passed"])
        prior = standby(session_id=1, last_disconnect_reason="K2_exit")
        self.assertTrue(audit([prior] + [dict(row, session_id=row["session_id"]+1)
                                        for row in rows], "cycles")["passed"])

    def test_quiet_cannot_pass_with_missing_hours_or_dial(self):
        self.assertFalse(audit([], "quiet")["passed"])
        rows = [standby(elapsed_ms=ms, uptime_ms=ms, wake_inferences=ms // 30)
                for ms in range(0, 72 * 3600000 + 1, 10000)]
        self.assertTrue(audit(rows, "quiet")["passed"])
        rows[5]["live_attempts"] = 1
        self.assertFalse(audit(rows, "quiet")["passed"])
        rows.pop(5)
        self.assertFalse(audit(rows, "quiet")["passed"])

    def test_local_test_must_have_real_progress_without_network(self):
        rows = [standby(wake_test=True), standby(wake_test=True, elapsed_ms=2500,
                                               uptime_ms=2500, wake_inferences=81, wake_hits=1)]
        self.assertTrue(audit(rows, "wake-test")["passed"])
        for key in ("wifi_radio", "live_open", "ringback_bursts", "uploaded_samples", "boot_id",
                    "wake_errors", "audio_rx_errors", "audio_tx_errors"):
            self.assertFalse(audit([rows[0], dict(rows[1], **{key: 2})], "wake-test")["passed"])
        for field in ("display_present", "wake_hits", "wake_inferences", "session_progress"):
            self.assertFalse(audit([rows[0], dict(rows[1], **{field: 0})], "wake-test")["passed"])
