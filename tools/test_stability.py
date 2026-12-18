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

    def test_camera_evidence_and_privacy(self):
        raw = standby(photo_stage="preview", vision_stage="idle", question="private",
                      vision_audio_ms="private", vision_result_ms=120, observation="private")
        entry = extract(PREFIX + json.dumps(raw).encode(), "both")
        self.assertNotIn("private", str(entry))
        self.assertEqual(entry["vision_result_ms"], 120)
        rows = [standby(photo_stage="preview", camera_preview=True, camera_photos=1,
                        camera_display_frames=t * 12, uptime_ms=t * 1000, elapsed_ms=t * 1000,
                        audio_queue_errors=0, playback_gaps=0, vision_preconnects=0)
                for t in range(0, 1801, 5)]
        result = audit(rows, "preview")
        self.assertTrue(result["passed"], result)
        self.assertEqual(result["median_fps"], 12)
        self.assertFalse(audit(rows[:-1], "preview")["passed"])
        review = [dict(r, photo_stage="review", confirmation_ready=r["uptime_ms"] < 30000,
                       review_version=7, screen_dim=r["uptime_ms"] >= 30000,
                       review_rendered=True, camera_display_frames=2) for r in rows]
        self.assertTrue(audit(review, "review")["passed"])
        for change in (dict(confirmation_ready=True), dict(review_version=8),
                       dict(review_rendered=False), dict(screen_dim=None)):
            bad = review.copy()
            bad[10] = dict(review[10], **change)
            self.assertFalse(audit(bad, "review")["passed"], change)
        bright = [dict(r, screen_dim=False, confirmation_ready=True) for r in review]
        self.assertIn("review_not_dimmed", audit(bright, "review")["errors"])
        review[4]["camera_photos"] = 2
        self.assertFalse(audit(review, "review")["passed"])
        rows[4]["wifi_radio"] = True
        self.assertFalse(audit(rows, "preview")["passed"])
        live = [dict(r, camera_photos=i, interaction="chat", camera_confirmed_requests=i,
                     microphone_mode="live", live_open=True, uploading=True,
                     session_id=1, uploaded_samples=i*80000) for i,r in enumerate(rows[:101])]
        self.assertTrue(audit(live, "camera-chat")["passed"])
        self.assertFalse(audit(live[:-1], "camera-chat")["passed"])
        live[4]["live_attempts"] = 2
        self.assertFalse(audit(live, "camera-chat")["passed"])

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
            chat(session_id=i), standby(session_id=i, last_disconnect_reason="K1_exit"))]
        self.assertTrue(audit(rows, "cycles")["passed"])
        self.assertFalse(audit(rows[:-1], "cycles")["passed"])
        self.assertFalse(audit(rows[:198] + rows[200:], "cycles")["passed"])
        prior = standby(session_id=1, last_disconnect_reason="K1_exit")
        self.assertTrue(audit([prior] + [dict(row, session_id=row["session_id"]+1)
                                        for row in rows], "cycles")["passed"])

    def test_quiet_cannot_pass_with_missing_hours_or_dial(self):
        self.assertFalse(audit([], "quiet")["passed"])
        rows = [standby(elapsed_ms=ms, uptime_ms=ms, microphone_mode="off", wake_inferences=0,
                        screen_sleep=True, backlight_held_low=True, display_visible=False,
                        backlight_errors=0, backlight_signal_high=False, camera_preview=False,
                        photo_stage="idle", active_transports=0, audio_powered=False)
                for ms in range(0, 72 * 3600000 + 1, 10000)]
        self.assertTrue(audit(rows, "quiet")["passed"])
        for key in ("audio_powered", "screen_sleep", "backlight_held_low", "active_transports",
                    "display_visible", "backlight_errors", "backlight_signal_high",
                    "camera_preview", "photo_stage"):
            before = rows[5].pop(key)
            self.assertIn("missing_or_invalid_" + key, audit(rows[:10], "quiet")["errors"])
            rows[5][key] = before
        for key in ("backlight_signal_high", "display_visible", "backlight_held_low",
                    "screen_sleep", "backlight_errors"):
            before = rows[5][key]
            rows[5][key] = not before
            self.assertFalse(audit(rows, "quiet")["passed"], key)
            rows[5][key] = before
        rows[5]["audio_powered"] = True
        self.assertFalse(audit(rows, "quiet")["passed"])
        rows[5]["audio_powered"] = False
        rows[5]["wake_inferences"] = 1
        self.assertFalse(audit(rows, "quiet")["passed"])
        rows[5]["wake_inferences"] = 0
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
