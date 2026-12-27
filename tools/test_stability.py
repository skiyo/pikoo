import json
import unittest

from stability import audit, extract, FIELDS, PREFIX, SETUPS, SOURCES


def standby(**extra):
    row = dict.fromkeys(FIELDS, 0)
    row.update(boot_id=1, board_id="waveshare-audio-v1.1", setup="both", display_present=True,
               interaction="standby", microphone_mode="local_wake", session_progress=True,
               last_disconnect_reason="none", wake_source="K1", elapsed_ms=0,
               wake_test=False)
    row.update(extra)
    return row


def chat(**extra):
    return standby(interaction="chat", greeting_audio_received=False, uploading=True,
                   live_open=True, microphone_mode="live", **extra)


class Stability(unittest.TestCase):
    def test_allowlist(self):
        raw = standby(sensitive="private", wake_trace="private")
        entry = extract(PREFIX + json.dumps(raw).encode(), "screen")
        self.assertEqual(set(entry), FIELDS | {"setup"})
        self.assertNotIn("private", str(entry))
        self.assertIsNone(extract(b"PIKOO_AGENT_SNAPSHOT private", "both"))
        self.assertIsNone(extract(PREFIX + b"{", "both"))

    def test_reference_and_manual_moments_require_distinct_call_evidence(self):
        rows = [chat(session_id=1, profile="pikoo-k1-live-v2", rtc=True, rtc_permitted=True,
                     rtc_sharing=True,rtc_frames=t,rtc_rx_full=0,rtc_started=1,rtc_closed=0,
                     display_visible=True,camera_preview=True,camera_display_frames=t*15,
                     uptime_ms=t*1000,elapsed_ms=t*1000,audio_queue_errors=0,playback_gaps=0,
                     uploaded_samples=t*16000,preview_width=224,preview_height=168,
                     snapshot_pending=0,snapshot_queued=t//20,snapshot_saved=t//20,
                     snapshot_uncertain=0,snapshot_failed=0,display_gap_max_us=80000)
                for t in range(0,121,2)]
        good = audit(rows,"camera-moments")
        self.assertTrue(good["passed"],good)
        self.assertEqual(good["saved"],6)
        self.assertFalse(audit(rows,"camera-qvga")["passed"])
        fallback=[dict(r,preview_width=320,preview_height=240) for r in rows]
        self.assertFalse(audit(fallback,"camera-qvga")["passed"])
        self.assertTrue(audit([dict(r,profile="pikoo-k1-qvga-v2")
                               for r in fallback],"camera-qvga")["passed"])
        ref=[dict(r,profile="pikoo-k3-live-v1",wake_source="K3") for r in rows]
        self.assertTrue(audit(ref,"camera-reference")["passed"])
        self.assertFalse(audit(ref,"camera-chat")["passed"])
        self.assertFalse(audit(rows[:-1],"camera-moments")["passed"])
        for change in ({"snapshot_pending":1},{"snapshot_saved":0},{"snapshot_queued":7},
                       {"snapshot_failed":1},{"snapshot_uncertain":1},{"preview_width":320}):
            bad = rows[:-1] + [dict(rows[-1],**change)]
            self.assertFalse(audit(bad,"camera-moments")["passed"],change)

    def test_camera_evidence_and_privacy(self):
        raw = standby(photo_stage="preview", rtc_frames=10, rtc_tx="private", observation="private")
        entry = extract(PREFIX + json.dumps(raw).encode(), "both")
        self.assertNotIn("private", str(entry))
        self.assertEqual(entry["rtc_frames"], 10)
        rows = [chat(session_id=1, profile="pikoo-k1-live-v2", rtc=True,
                     rtc_permitted=True, rtc_sharing=True, rtc_frames=t, rtc_rx_full=0,
                     rtc_started=1, rtc_closed=0, display_visible=True, camera_preview=True,
                     camera_display_frames=t*15, uptime_ms=t*1000, elapsed_ms=t*1000,
                     audio_queue_errors=0, playback_gaps=0, uploaded_samples=t*16000)
                for t in range(0,61,2)]
        result = audit(rows, "camera-chat")
        self.assertTrue(result["passed"], result)
        quiet = [dict(r, rtc_video_unchanged=2*i-i*2//3,
                      rtc_video_refresh=i*2//3, rtc_frames=i*2//3)
                 for i, r in enumerate(rows)]
        sampled = audit(quiet, "camera-chat")
        self.assertTrue(sampled["passed"], sampled)
        self.assertEqual((sampled["shared_frames"], sampled["rtc_video_unchanged"]), (20, 40))
        stalled = [dict(r, rtc_frames=0) for r in quiet]
        self.assertIn("remote_video_stalled", audit(stalled, "camera-chat")["errors"])
        quiet[10]["rtc_video_unchanged"] = 0
        self.assertIn("invalid_video_sample_counts", audit(quiet, "camera-chat")["errors"])
        monitored = [dict(row, rtc_video_reports=i, rtc_video_markers=i*2,
                          rtc_video_covered=max(0, i*2-1), rtc_video_peak_loss=0, rtc_video_gaps=0,
                          rtc_video_fraction=0, rtc_video_nack=0, rtc_video_pli=0)
                     for i, row in enumerate(rows)]
        self.assertTrue(audit(monitored, "camera-chat")["passed"])
        for change, cause in (({"rtc_video_peak_loss": 1}, "receiver_reported_loss"),
                              ({"rtc_video_nack": 1}, "receiver_reported_loss"),
                              ({"rtc_video_fraction": 2}, "receiver_reported_loss"),
                              ({"rtc_video_gaps": 1}, "sender_sequence_gap"),
                              ({"rtc_video_covered": 0}, "receiver_progress_unconfirmed"),
                              ({"rtc_video_reports": 0}, "receiver_progress_unconfirmed")):
            bad = [dict(row, **change) for row in monitored]
            self.assertIn(cause, audit(bad, "camera-chat")["errors"])
        for counter in ("rx_overruns", "mic_starvations"):
            measured = [dict(r, **{counter: 12}) for r in rows]
            self.assertTrue(audit(measured, "camera-chat")["passed"])
            measured[-1][counter] += 1
            self.assertIn("restart_or_media_error", audit(measured, "camera-chat")["errors"])
            del measured[-1][counter]
            self.assertIn("incomplete_camera_evidence", audit(measured, "camera-chat")["errors"])
        held = [dict(r, rtc_tx=i*50, rtc_silence=min(i,1)*50,
                     greeting_requested=True, rtc_opening_pending_ms=2000 if i==1 else 0,
                     uploaded_samples=max(0,i-1)*32000) for i,r in enumerate(rows)]
        self.assertTrue(audit(held, "camera-chat")["passed"])
        for change in (dict(rtc_tx=0), dict(rtc_silence=0), dict(greeting_requested=False),
                       dict(rtc_opening_pending_ms=40), dict(rtc_opening_pending_ms=3200)):
            stall = [held[0], dict(held[1], **change), *held[2:]]
            self.assertIn("audio_or_video_stalled", audit(stall, "camera-chat")["errors"])
        self.assertEqual(result["median_fps"], 15)
        self.assertFalse(audit(rows[:-1], "camera-chat")["passed"])
        for change in (dict(wake_source="K3"), dict(boot_id=2), dict(live_attempts=2),
                       dict(rtc_permitted=False), dict(camera_preview=False), dict(muted=True),
                       dict(uploaded_samples=0), dict(rtc_sharing=False), dict(rtc_closed=1),
                       dict(playback_gaps=1), dict(rtc_frames=None), dict(rtc_rx_full=1)):
            bad = rows.copy()
            bad[5] = dict(rows[5], **change)
            self.assertFalse(audit(bad, "camera-chat")["passed"], change)
        self.assertFalse(audit([dict(r, rtc_frames=1) for r in rows], "camera-chat")["passed"])
        frozen = [dict(r, rtc_frames=min(r["rtc_frames"], 36)) for r in rows]
        self.assertIn("remote_video_stalled", audit(frozen, "camera-chat")["errors"])
        paced = [dict(r, rtc_video_errors=0, rtc_video_slow=i, rtc_frames=i) for i, r in enumerate(rows)]
        self.assertTrue(audit(paced, "camera-chat")["passed"])
        paced[-1]["rtc_video_errors"] = 1
        self.assertIn("restart_or_media_error", audit(paced, "camera-chat")["errors"])

    def test_matrix_unique_boot_and_session(self):
        rows = []
        for setup in SETUPS:
            for source in SOURCES:
                for _ in range(10):
                    rows.append(chat(boot_id=1+len(rows), session_id=1, wake_source=source,
                                     setup=setup, display_present=setup in ("both", "screen")))
        self.assertTrue(audit(rows, "matrix")["passed"])
        self.assertFalse(audit(rows[:-1] + [rows[0]], "matrix")["passed"])
        rows[-1]["rtc_permitted"] = True
        self.assertFalse(audit(rows, "matrix")["passed"])

    def test_cycles_require_return_to_standby(self):
        rows = [entry for i in range(1, 201) for entry in (
            chat(session_id=i), standby(session_id=i, last_disconnect_reason="manual_exit"))]
        self.assertTrue(audit(rows, "cycles")["passed"])
        self.assertFalse(audit(rows[:-1], "cycles")["passed"])
        self.assertFalse(audit(rows[:198] + rows[200:], "cycles")["passed"])
        prior = standby(session_id=1, last_disconnect_reason="manual_exit")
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
