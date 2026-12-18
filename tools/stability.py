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
SOURCES = ("USB", "K1", "keyword")
FIELDS = set("""
boot_id reset_reason uptime_ms session_id wake_source wake_score_at_trigger
wake_audio_rms button_duration_ms last_session_phase last_disconnect_reason
ws_close_code greeting_requested greeting_audio_received audio_rx_errors
audio_tx_errors interaction camera_confirmed_requests microphone_mode
display_present camera_present wifi_radio live_open ringback_bursts
connected_cues uploaded_samples live_attempts session_progress wake_test
wake_inferences wake_hits wake_errors muted uploading task_failures
""".split())


# Optional so the baseline firmware and camera-free builds still collect.
CAMERA_COUNTERS = set("""
camera_preview camera_preview_frames camera_display_frames camera_first_frame_ms
camera_preview_drops camera_preview_resets shelf_open
camera_preview_latency_ms camera_decode_us camera_preview_fps camera_photos
review_version review_rendered confirmation_ready camera_http_status photo_silence_frames vision_worker
vision_stack_free vision_result_ms vision_audio_ms vision_reuse vision_preconnects
vision_cancelled vision_stale http_deferred active_transports internal_min
internal_largest dma_largest psram_peak playback_gaps playback_gap_max_us
audio_queue_errors live_greetings audio_powered auto_sleep power_blockers sd_retries sd_disconnects
screen_dim photo_storage photo_memory screen_sleep display_visible backlight_held_low backlight_signal_high backlight_errors
""".split())
CAMERA_STATES = {
    "photo_stage": {"idle", "preview", "capturing", "review", "sending", "answer"},
    "vision_stage": {"idle", "waiting_network", "queued", "encoding", "uploading",
                     "waiting_result", "completed", "failed", "cancelled"},
}
CAMERA_MODES = ("preview", "review", "camera-chat")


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


def camera_audit(first, rows, mode):
    """Check sampled continuity. Physical controls, spoken content and panel
    brightness still require a human observer."""
    problems = set()
    rates = []
    previous = first
    samples = 0
    live = mode == "camera-chat"
    saw_dim = False
    stable = ("boot_id", "session_id", "live_attempts", "ringback_bursts",
              "connected_cues", "audio_rx_errors", "audio_tx_errors",
              "playback_gaps", "audio_queue_errors", "vision_preconnects")
    if not live:
        stable += ("uploaded_samples", "camera_photos", "camera_confirmed_requests")
    required = set(stable) | {"camera_photos", "camera_display_frames", "photo_stage"}
    for row in chain((first,), rows):
        if not required.issubset(row):
            return {"passed": False, "errors": ["incomplete_camera_evidence"]}
        if row["setup"] != "both" or not row["boot_id"] or row["display_present"] is not True:
            problems.add("check_hardware")
        if not row["session_progress"] or row["task_failures"]:
            problems.add("task_health")
        if any(row[k] != first[k] for k in stable):
            problems.add("unexpected_activity_or_error")
        if live:
            if (row["interaction"] != "chat" or not row["live_open"] or
                    row["microphone_mode"] != "live" or not row["uploading"]):
                problems.add("lost_voice")
        else:
            if row["photo_stage"] != mode or row["wifi_radio"] or row["live_open"] or row["uploading"]:
                problems.add("lost_local_mode")
            if mode == "review":
                version = row.get("review_version")
                dim = row.get("screen_dim")
                if (type(version) is not int or version <= 0 or
                        version != first.get("review_version") or
                        row.get("review_rendered") is not True or
                        type(dim) is not bool or type(row.get("confirmation_ready")) is not bool):
                    problems.add("incomplete_review_evidence")
                elif dim:
                    saw_dim = True
                    if row["confirmation_ready"]:
                        problems.add("dim_confirmation_enabled")
                elif saw_dim or not row["confirmation_ready"]:
                    problems.add("lost_review")
                elif row["uptime_ms"] - first["uptime_ms"] > 40000:
                    problems.add("review_not_dimmed")
        if samples:
            gap = row["uptime_ms"] - previous["uptime_ms"]
            if not (0 < gap <= 10000 and 0 < row["elapsed_ms"] - previous["elapsed_ms"] <= 10000):
                problems.add("sampling_gap")
            if live and row["uploaded_samples"] <= previous["uploaded_samples"]:
                problems.add("mic_stalled")
            if mode == "preview":
                frames = row["camera_display_frames"] - previous["camera_display_frames"]
                if frames <= 0 or not row.get("camera_preview"):
                    problems.add("preview_stalled")
                elif gap > 0:
                    rates.append(1000 * frames / gap)
        samples += 1
        previous = row
    duration = min(previous[k] - first[k] for k in ("elapsed_ms", "uptime_ms"))
    shots = previous["camera_photos"] - first["camera_photos"]
    if mode == "review" and (not saw_dim or first.get("confirmation_ready") is not True):
        problems.add("missing_review_transition")
    if live and shots < 100:
        problems.add("under_100_shots")
    if not live and duration < 1800000:
        problems.add("under_30min")
    return dict(passed=not problems, errors=sorted(problems), samples=samples,
                duration_ms=duration, shots=shots, median_fps=median(rates) if rates else None)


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
                "connected_cues", "uploaded_samples", "camera_confirmed_requests")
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
                row["display_present"] is not False or row["camera_confirmed_requests"]):
            problems.add("headless_photo_guard")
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
                                    or row.get("active_transports")):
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
            if row["last_disconnect_reason"] not in ("none", "standby", "K1_exit", "muted"):
                failed.add(key)
            if row["wake_source"] == "power_on":
                problems.add("unexpected_auto_dial")
            if row["wake_source"] not in SOURCES:
                problems.add("unexpected_source")
            if row["interaction"] == "standby" and key not in seen:
                problems.add("missing_chat_evidence")
        if mode == "cycles" and not 0 <= row["session_id"] - previous["session_id"] <= 1:
            problems.add("missed_session")
        if row["interaction"] == "chat" and row["greeting_audio_received"] and row["uploading"]:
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
