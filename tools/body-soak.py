#!/usr/bin/env python3
"""Legacy 2/8 hour diagnostic milestones. Use stability.py for acceptance."""
import argparse
import json
from pathlib import Path
import re
import sys
import time

COUNTERS = ('rx_errors', 'tx_errors', 'playback_gaps')
REQUIRED = (*COUNTERS, 'uptime_ms', 'internal')
MAX_GAP = 45  # 30 s polling plus 15 s scheduling margin


def observe(report, line, elapsed):
    if b'diag: board=' not in line:
        return
    fields = dict(re.findall(r'(\w+)=([^\s]+)', line.decode(errors='replace')))
    if not all(re.fullmatch(r'[0-9]{1,20}', fields.get(k, '')) for k in REQUIRED):
        report['invalid_samples'] += 1
        return
    values = {k: int(fields[k]) for k in REQUIRED}
    gap = elapsed - report['last_sample_s']
    if gap > MAX_GAP:
        report['gaps'] += 1
    if report['samples']:
        delta = values['uptime_ms'] - report['last']['uptime_ms']
        if delta <= 0:
            report['resets'] += 1
        if delta > MAX_GAP * 1000:
            report['gaps'] += 1
    report['last'] = values
    report['last_sample_s'] = elapsed
    report['samples'] += 1
    for key in COUNTERS:
        report[key] = max(report[key], values[key])
    previous = report['min_internal']
    report['min_internal'] = min(previous, values['internal']) if previous is not None else values['internal']


def passed(report):
    return (report['samples'] >= 2 and
            report['elapsed_seconds'] >= report['requested_seconds'] and
            report['elapsed_seconds'] - report['last_sample_s'] <= MAX_GAP and
            not any(report[k] for k in ('resets', 'gaps', 'invalid_samples', *COUNTERS)))


def main():
    from usb_serial import ConsoleSerial
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', required=True)
    parser.add_argument('--seconds', type=int, default=28800)
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    if args.seconds < 1:
        parser.error('seconds must be positive')
    print('Deprecated diagnostic only. Use stability.py watch and audit for acceptance.', file=sys.stderr)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    port = ConsoleSerial(port=None, baudrate=115200, timeout=.2, write_timeout=2)
    port.dtr = port.rts = False
    port.port = args.port
    report = dict(started_unix=time.time(), requested_seconds=args.seconds, elapsed_seconds=0,
                  samples=0, resets=0, gaps=0, invalid_samples=0, last_sample_s=0, rx_errors=0,
                  tx_errors=0, playback_gaps=0, min_internal=None, milestones={}, status='running')
    pending = b''
    start = time.monotonic()
    next_query = 0

    def save():
        temp = args.out.with_name(args.out.name + '.tmp')
        temp.write_text(json.dumps(report, indent=2))
        temp.replace(args.out)

    try:
        with port:
            while True:
                elapsed = time.monotonic() - start
                report['elapsed_seconds'] = elapsed
                for milestone in (7200, 28800):
                    if elapsed >= milestone and str(milestone) not in report['milestones']:
                        report['milestones'][str(milestone)] = {
                            k: report[k] for k in ('elapsed_seconds', 'samples', 'resets', 'gaps', *COUNTERS)}
                if elapsed >= args.seconds:
                    break
                if elapsed >= next_query:
                    port.write(b'status\n')
                    next_query = elapsed + 30
                    save()
                pending += port.read(8192)
                while b'\n' in pending:
                    line, pending = pending.split(b'\n', 1)
                    observe(report, line, elapsed)
                if len(pending) > 65536:
                    pending = b''
                    report['invalid_samples'] += 1
        if b'diag: board=' in pending:
            report['invalid_samples'] += 1
        report['status'] = 'passed' if passed(report) else 'failed'
    except BaseException as exc:
        report['status'] = 'interrupted' if isinstance(exc, KeyboardInterrupt) else 'failed'
        report['error'] = type(exc).__name__
        raise
    finally:
        save()
        print(json.dumps({k: report[k] for k in ('status','elapsed_seconds','samples','resets','gaps',*COUNTERS)}))
    return 0 if report['status'] == 'passed' else 1


if __name__ == '__main__':
    sys.exit(main())
