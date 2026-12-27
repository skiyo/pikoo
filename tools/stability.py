#!/usr/bin/env python3
"""Collect allowlisted Audio Board counters and check offline acceptance evidence."""
import argparse
from collections import Counter
from itertools import chain
import json
import os
from pathlib import Path
from statistics import median
import time

PREFIX = b"PIKOO_EXTENSIONS "
SETUPS = ("both", "screen", "camera", "neither")
SOURCES = ("K1",)
FIELDS = set("""
boot_id reset_reason uptime_ms session_id wake_source wake_score_at_trigger
wake_audio_rms button_duration_ms last_session_phase last_disconnect_reason
ws_close_code greeting_requested greeting_audio_received audio_rx_errors
audio_tx_errors interaction microphone_mode
display_present camera_present wifi_radio live_open ringback_bursts
connected_cues uploaded_samples live_attempts session_progress wake_test
wake_inferences wake_hits wake_errors muted uploading task_failures
""".split())


# Optional so the baseline firmware and camera-free builds still collect.
CAMERA_COUNTERS = set("""
camera_preview camera_preview_frames camera_display_frames camera_first_frame_ms
camera_preview_drops camera_preview_resets shelf_open
snapshot_pending snapshot_peak snapshot_queued snapshot_saved snapshot_failed snapshot_uncertain photo_links_saved
preview_width preview_height display_gap_max_us
camera_preview_latency_ms camera_decode_us camera_preview_fps
rtc rtc_mic rtc_silence rtc_optional_errors rtc_permitted rtc_sharing rtc_tx rtc_rx rtc_rx_full rtc_rx_pending rtc_rx_peak
rtc_max_gap_ms rtc_frames rtc_offered rtc_captured rtc_video_unchanged rtc_video_refresh rtc_drop rtc_encode_us rtc_started rtc_closed
rtc_video_slow rtc_video_peak_ms rtc_video_expired rtc_video_cancelled rtc_video_errors rtc_video_fault
rtc_frame_peak_ms rtc_frame_late rtc_stale_runs rtc_opening_pending_ms rtc_opening_peak_ms
rx_overruns mic_starvations
http_deferred active_transports internal_min
internal_largest dma_largest psram_peak playback_gaps playback_gap_max_us
audio_queue_errors live_greetings audio_powered auto_sleep power_blockers sd_retries sd_disconnects
screen_dim screen_sleep display_visible backlight_held_low backlight_signal_high backlight_errors
""".split())
VIDEO_RECEIVER = tuple("rtc_video_" + field for field in
                       ("reports", "markers", "covered", "peak_loss", "fraction", "nack", "pli", "gaps"))
CAMERA_COUNTERS.update(VIDEO_RECEIVER)
CAMERA_STATES = {"photo_stage": {"idle", "preview"},
                 "profile": {"pikoo-k1-live-v2", "pikoo-k1-voice-v2", "pikoo-k1-qvga-v2", "pikoo-k3-live-v1"}}
CAMERA_MODES = ("camera-chat", "camera-reference", "camera-moments", "camera-qvga")


def extract(line, setup):
    if not line.startswith(PREFIX):
        return None
    try:
        status = json.loads(line[len(PREFIX):])
    except (UnicodeError, ValueError):
        return None
    if not isinstance(status, dict) or status.get("board_id") != "waveshare-audio-v1.1":
        return None
    if not FIELDS.issubset(status):
        return None
    # USB also carries private administrative replies. Never save raw lines.
    row = dict({key: status[key] for key in FIELDS}, setup=setup)
    for key in CAMERA_COUNTERS:
        if isinstance(status.get(key), (bool, int, float)):
            row[key] = status[key]
    for key, allowed in CAMERA_STATES.items():
        if isinstance(status.get(key), str) and status[key] in allowed:
            row[key] = status[key]
    return row


def watch(args):
    from serial import SerialException
    from usb_serial import ConsoleSerial
    from monitor_control import registered_socket
    if registered_socket(args.port):
        raise SystemExit("Close the running USB monitor first.")
    start = time.monotonic()
    with os.fdopen(os.open(args.out, os.O_EXCL | os.O_CREAT | os.O_WRONLY, 0o600), "w") as log:
        while time.monotonic() - start < args.seconds:
            if time.monotonic() - start > 20 and not log.tell():
                raise SystemExit("No valid Audio Board status. Check port and firmware.")
            try:
                port = ConsoleSerial(None, baudrate=115200, timeout=1, write_timeout=2)
                port.dtr = port.rts = False
                port.port = args.port
                with port:
                    poll = 0
                    while time.monotonic() - start < args.seconds:
                        at = time.monotonic()
                        if at >= poll:
                            port.write(b"\nstatus\n")
                            poll = at + 2
                        entry = extract(port.read_until(size=8192), args.setup)
                        if entry:
                            entry["elapsed_ms"] = int((time.monotonic() - start) * 1000)
                            print(json.dumps(entry, separators=(",", ":")), file=log, flush=True)
                        elif at - start > 20 and not log.tell():
                            raise SystemExit("No valid Audio Board status. Check port and firmware.")
            except SerialException:
                time.sleep(2)  # A cold boot can detach USB.
        if not log.tell():
            raise SystemExit("No device evidence collected.")


def opening_progress(previous, row, up):
    """Prove capture AND RTP progress during a K1 hello. Silence alone fails."""
    fields = ("rtc_opening_pending_ms", "rtc_tx", "rtc_silence")
    if row.get("greeting_requested") is not True or not all(
            type(sample.get(k)) is int and sample[k] >= 0
            for k in fields for sample in (previous, row)):
        return False
    held, packets, silence = (row[k] - previous[k] for k in fields)
    # Up to one media tick of sampling skew at each end plus one AFE frame.
    return (0 < held <= 3000 and row[fields[0]] <= 3000 and held % 40 == 0
            and abs(held - up) <= 120 and packets > 0 and silence > 0
            and abs(packets - silence) <= 1 and abs(packets * 40 - up) <= 120)


def camera_audit(first, rows, mode):
    """Use a continuous call segment. Opening the camera alone no longer authorizes a call."""
    stable = ("boot_id", "session_id", "live_attempts", "ringback_bursts", "connected_cues",
              "audio_rx_errors", "audio_tx_errors", "audio_queue_errors", "playback_gaps",
              "rtc_started", "rtc_closed", "rtc_rx_full")
    stable += tuple(k for k in ("rtc_video_errors", "rx_overruns", "mic_starvations")
                    if k in first)
    reference = mode == "camera-reference"
    saving = mode in ("camera-moments", "camera-qvga")
    profile, key = ("pikoo-k3-live-v1", "K3") if reference else ("pikoo-k1-live-v2", "K1")
    if mode == "camera-qvga":
        profile = "pikoo-k1-qvga-v2"
    counts = ("elapsed_ms", "uptime_ms", "camera_display_frames", "rtc_frames", "uploaded_samples")
    extra = ()
    if saving:
        stable += ("snapshot_failed", "snapshot_uncertain")
        extra = ("snapshot_queued", "snapshot_saved", "snapshot_pending", "display_gap_max_us")
        size = (320, 240) if mode == "camera-qvga" else (224, 168)
    samples = tuple(k for k in ("rtc_video_unchanged", "rtc_video_refresh") if k in first)
    extra += samples
    previous, rates, problems = first, [], set()
    last_remote = last_report = first.get("uptime_ms")
    # Older captures have no receiver evidence. Keep them comparable, but
    # never infer remote receipt from a working LCD or successful send.
    measured = any(k in first for k in VIDEO_RECEIVER)
    if measured:
        extra += VIDEO_RECEIVER
    for index, row in enumerate(chain((first,), rows)):
        if not all(type(row.get(k)) is int and row[k] >= 0 for k in (*stable, *counts, *extra)):
            return dict(passed=False, errors=["incomplete_camera_evidence"])
        if not all(row[k] == first[k] for k in stable):
            problems.add("restart_or_media_error")
        if (not row["session_id"] or not row["boot_id"] or row["setup"] != "both" or
                row["wake_source"] != key or row["interaction"] != "chat" or row["task_failures"] or
                row["microphone_mode"] != "live" or row.get("profile") != profile or
                row["muted"] or row["wake_test"] or not all(row.get(k) is True for k in
                ("display_present", "display_visible", "live_open", "uploading", "session_progress",
                 "camera_preview", "rtc", "rtc_permitted", "rtc_sharing"))):
            problems.add("missing_live_video")
        if saving:
            if (row.get("preview_width"),row.get("preview_height")) != size:
                problems.add("preview_size_changed")
            if (row["snapshot_saved"] > row["snapshot_queued"] or
                    any(row[k] < previous[k] for k in ("snapshot_saved","snapshot_queued"))):
                problems.add("invalid_snapshot_counts")
        if any(row[k] < previous[k] for k in samples):
            problems.add("invalid_video_sample_counts")
        if measured:
            if any(row[k] < previous[k] for k in VIDEO_RECEIVER):
                problems.add("video_feedback_reset")
            if row["rtc_video_peak_loss"] or row["rtc_video_fraction"] or row["rtc_video_nack"]:
                problems.add("receiver_reported_loss")
            if row["rtc_video_gaps"]:
                problems.add("sender_sequence_gap")
            if row["rtc_video_covered"] > previous["rtc_video_covered"]:
                last_report = row["uptime_ms"]
            elif row["uptime_ms"] - last_report >= 10000:
                problems.add("receiver_progress_unconfirmed")
        if index:
            elapsed, up, frames, remote, voice = [row[k] - previous[k] for k in counts]
            if not 0 < elapsed <= 10000 or not 0 < up <= 10000:
                problems.add("sampling_gap")
            else:
                rates.append(frames * 1000 / up)
            holding = (voice == 0 and row["uptime_ms"] - first["uptime_ms"] <= 7000
                       and opening_progress(previous, row, up))
            if frames <= 0 or (voice <= 0 and not holding) or remote < 0:
                problems.add("audio_or_video_stalled")
            # Even with the freshness indicator, verify frame progress. A live
            # LCD and one initial frame cannot establish uplink continuity.
            if remote > 0:
                last_remote = row["uptime_ms"]
            elif row["uptime_ms"] - last_remote >= 5000:
                problems.add("remote_video_stalled")
        previous = row
    duration = min(previous[k] - first[k] for k in counts[:2])
    if duration < (60000 if mode == "camera-chat" else 120000):
        problems.add("short_call")
    moments = {}
    if saving:
        saved = previous["snapshot_saved"] - first["snapshot_saved"]
        if (saved < 2 or saved != previous["snapshot_queued"] - first["snapshot_queued"] or
                first["snapshot_pending"] or previous["snapshot_pending"]):
            problems.add("unconfirmed_snapshots")
        moments.update(saved=saved, preview_size=list(size),
                       max_display_gap_us=previous["display_gap_max_us"])
    if measured:
        if previous["rtc_video_reports"] <= first["rtc_video_reports"]:
            problems.add("receiver_progress_unconfirmed")
        moments.update({k: previous[k] for k in VIDEO_RECEIVER})
    # Counters are local decisions. Never add skipped images to the number
    # of frames sent or treat them as remote progress.
    moments.update({k: previous[k] - first[k] for k in samples})
    sent = previous["rtc_frames"] - first["rtc_frames"]
    if sent <= 0:
        problems.add("no_shared_frames")
    return dict(passed=not problems, errors=sorted(problems), samples=len(rates)+1,
                median_fps=median(rates) if rates else 0, shared_frames=sent,
                max_audio_gap_ms=previous.get("rtc_max_gap_ms"), **moments)


def audit(rows, mode):
    rows = iter(rows)
    first = next(rows, None)
    if first is None:
        return {"passed": False, "errors": ["empty"]}
    if mode in CAMERA_MODES:
        return camera_audit(first, rows, mode)
    problems = set()
    passed, completed, pending, seen = Counter(), set(), set(), {}
    samples = 0
    initial = first["boot_id"], first["session_id"]
    baseline = ("boot_id", "session_id", "live_attempts", "ringback_bursts",
                "connected_cues", "uploaded_samples")
    previous = first
    last_progress = first
    boots = {}
    failed = set()
    for row in chain((first,), rows):
        samples += 1
        if row["setup"] not in SETUPS or not row["boot_id"]:
            problems.add("invalid_setup_or_boot")
        if not row["session_progress"] or row["task_failures"]:
            problems.add("task_health")
        if row["setup"] in ("both", "screen") and row["display_present"] is not True:
            problems.add("display_unconfirmed")
        if row["setup"] in ("camera", "neither") and (
                row["display_present"] is not False or row.get("rtc_sharing") or row.get("rtc_permitted")):
            problems.add("headless_video_guard")
        if row["boot_id"] in boots and boots[row["boot_id"]] != row["setup"]:
            problems.add("setup_changed_without_power_cycle")
        boots[row["boot_id"]] = row["setup"]
        if mode in ("quiet", "wake-test", "cycles"):
            elapsed = row["elapsed_ms"] - previous["elapsed_ms"]
            up = row["uptime_ms"] - previous["uptime_ms"]
            if row["boot_id"] != first["boot_id"] or not 0 <= elapsed <= 10000 or not 0 <= up <= 10000:
                problems.add("reset_or_sampling_gap")
        if mode in ("quiet", "wake-test"):
            if (row["wake_errors"] != first["wake_errors"] or
                    row["audio_rx_errors"] != first["audio_rx_errors"] or
                    row["audio_tx_errors"] != first["audio_tx_errors"]):
                problems.add("audio_or_wake_error")
            if row["wake_inferences"] != last_progress["wake_inferences"]:
                last_progress = row
            if mode == "quiet":
                evidence = dict(audio_powered=bool, camera_preview=bool,
                                active_transports=int, photo_stage=str)
                if row["display_present"]:
                    evidence.update(screen_sleep=bool, display_visible=bool,
                                    backlight_held_low=bool, backlight_signal_high=bool,
                                    backlight_errors=int)
                for field, expected in evidence.items():
                    if type(row.get(field)) is not expected:
                        problems.add("incomplete_power_evidence")
                        problems.add("missing_or_invalid_" + field)
            if mode == "quiet" and (row.get("audio_powered") or row.get("camera_preview")
                                    or row.get("photo_stage", "idle") != "idle"
                                    or row.get("active_transports") or row.get("rtc_sharing") or row.get("rtc_permitted")):
                problems.add("unexpected_standby_activity")
            # The old manual screen_sleep flag alone did not describe standby.
            if mode == "quiet" and row["display_present"] and "backlight_held_low" in row:
                if (not row.get("screen_sleep") or not row["backlight_held_low"] or
                        row.get("display_visible", True) or row.get("backlight_signal_high", True) or
                        row.get("backlight_errors") != 0):
                    problems.add("backlight_not_off")
            if mode == "quiet" and row["wake_inferences"] != first["wake_inferences"]:
                problems.add("unexpected_inference")
            if mode == "wake-test" and row["elapsed_ms"] - last_progress["elapsed_ms"] > 10000:
                problems.add("wake_stalled")
            if any(row[k] != first[k] for k in baseline) or row["live_open"] or row["wifi_radio"]:
                problems.add("unexpected_connection")
            if (row["interaction"] != "standby" or row["microphone_mode"] != ("off" if mode == "quiet" else "local_wake")
                    or row["muted"] or row["uploading"] or row["wake_test"] != (mode == "wake-test")):
                problems.add("wrong_standby_mode")
        key = row["boot_id"], row["session_id"]
        # A continuous cycle run can start in standby after an earlier call.
        preexisting = mode == "cycles" and first["interaction"] == "standby" and key == initial
        if mode in ("cycles", "matrix") and row["session_id"] and not preexisting:
            if row["last_disconnect_reason"] not in ("none", "standby", "manual_exit", "muted"):
                failed.add(key)
            if row["wake_source"] == "power_on":
                problems.add("unexpected_auto_dial")
            if row["wake_source"] not in SOURCES:
                problems.add("unexpected_source")
            if row["interaction"] == "standby" and key not in seen:
                problems.add("missing_chat_evidence")
        if mode == "cycles" and not 0 <= row["session_id"] - previous["session_id"] <= 1:
            problems.add("missed_session")
        if row["interaction"] == "chat" and row["uploading"]:
            if preexisting or not row["session_id"]:
                problems.add("invalid_session")
            if row["microphone_mode"] != "live" or not row["live_open"]:
                problems.add("missing_live_audio")
            if row["wake_source"] in SOURCES and key not in seen:
                seen[key] = row["setup"]
                passed[row["setup"], row["wake_source"]] += 1
                pending.add(key)
        if row["interaction"] == "standby" and key in pending:
            completed.add(key)
            pending.discard(key)
        previous = row
    last = previous
    if mode in ("quiet", "wake-test"):
        if mode == "wake-test" and last["wake_hits"] <= first["wake_hits"]:
            problems.add("no_test_hit")
        if mode == "quiet" and last["wake_hits"] != first["wake_hits"]:
            problems.add("unexpected_wake_hit")
        if mode == "wake-test" and last["wake_inferences"] == first["wake_inferences"]:
            problems.add("wake_not_progressing")
        if mode == "quiet" and min(last[k] - first[k] for k in ("uptime_ms", "elapsed_ms")) < 72 * 3600000:
            problems.add("under_72h")
    if failed:
        problems.add("failed_session")
    if mode == "matrix":
        if any(passed[d, s] < 10 for d in SETUPS for s in SOURCES):
            problems.add("incomplete_matrix")
    if mode == "cycles" and (len(completed) < 200 or pending):
        problems.add("incomplete_cycles")
    return dict(passed=not problems, errors=sorted(problems), samples=samples,
                successes={f"{d}/{s}": n for (d, s), n in passed.items()},
                completed_cycles=len(completed))


def command_parser():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    sub = parser.add_subparsers(dest="action", required=True)
    w = sub.add_parser("watch", help="Send status only. No wake, configuration, or audio commands.")
    w.add_argument("--port", required=True)
    w.add_argument("--setup", choices=SETUPS, required=True, help="Physical setup verified by the operator")
    w.add_argument("--seconds", type=int, required=True)
    w.add_argument("--out", type=Path, required=True)
    a = sub.add_parser("audit")
    a.add_argument("mode", choices=("matrix", "cycles", "quiet", "wake-test", *CAMERA_MODES))
    a.add_argument("files", type=Path, nargs="+")
    return parser


def main():
    parser = command_parser()
    args = parser.parse_args()
    if args.action == "watch":
        if args.seconds <= 0:
            parser.error("--seconds must be positive")
        return watch(args)
    if args.mode != "matrix" and len(args.files) != 1:
        parser.error("Use one uninterrupted log for this check.")
    def records():
        for path in args.files:
            with path.open() as source:
                for number, line in enumerate(source, 1):
                    try:
                        row = json.loads(line)
                        if not isinstance(row, dict) or not (FIELDS | {"setup", "elapsed_ms"}) <= row.keys():
                            raise ValueError("incomplete status")
                    except ValueError as error:
                        raise SystemExit(f"Invalid evidence in {path} at line {number}") from error
                    yield row
    result = audit(records(), args.mode)
    print(json.dumps(result, indent=2))
    raise SystemExit(0 if result["passed"] else 1)


if __name__ == "__main__":
    main()
