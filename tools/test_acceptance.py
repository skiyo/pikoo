# SPDX-License-Identifier: Apache-2.0
"""Regression tests for offline evidence without a board or inference."""
import contextlib
import io
import json
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import types
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]


class Acceptance(unittest.TestCase):
    def test_late_commit_is_never_replayed(self):
        with tempfile.TemporaryDirectory() as tmp:
            snapshot = Path(tmp) / 'example.json'
            snapshot.write_text('{"version":2}')
            for action in ('import', 'recover'):
                for outcome in (10, 16, 59, 61, 76, 'lost', 'uncertain', 'rejected'):
                    with self.subTest(action=action, outcome=outcome):
                        clock, sent = [1], []
                        class Port:
                            def __init__(self, **_): self.step = 0
                            def __enter__(self): return self
                            def __exit__(self, *_): pass
                            def reset_input_buffer(self): pass
                            def write(self, b): sent.append(b)
                            def read_until(self, size):
                                self.step += 1
                                if self.step == 1:
                                    return b'diag: board=test muted=1 upload=0 state=5 \n'
                                if self.step == 2:
                                    return b'agent usb ready\n'
                                if outcome == 'lost':
                                    raise OSError('disconnected')
                                if isinstance(outcome, str):
                                    return b'agent usb result=' + outcome.encode() + b'\n'
                                clock[0] += 1
                                if clock[0]-1 == outcome:
                                    return b'agent usb result=ok_reboot\n'
                                return b'boot\n'
                        args = ['local-agent-usb.py', '--port', 'FAKE', action, str(snapshot)]
                        with patch.dict(sys.modules, {'usb_serial': types.SimpleNamespace(ConsoleSerial=Port)}), \
                                patch.object(sys, 'argv', args), patch('time.sleep'), \
                                patch('time.monotonic', side_effect=lambda: clock[0]), \
                                contextlib.redirect_stdout(io.StringIO()):
                            def run():
                                runpy.run_path(str(ROOT/'tools/local-agent-usb.py'), run_name='__main__')
                            if isinstance(outcome, int) and outcome <= 61:
                                run()
                            else:
                                expect = 'rejected' if outcome == 'rejected' else 'outcome unknown'
                                with self.assertRaisesRegex(SystemExit, expect):
                                    run()
                        self.assertEqual(sent.count(b'{"version":2}'), 1)
                        self.assertEqual(sent.count(b'agent '+action.encode()+b'\n'), 1)

    def test_reset_checks_even_with_optimization(self):
        test = """
import runpy, sys
check = runpy.run_path(sys.argv[1])['verify_peaks']
check([0.10, 0.10, 0.10], 0.11)
for peaks in ([], [0.1], [0.1,0.1,0.2], [0.5]*3, [float('nan')]*3, [True]*3):
    try:
        check(peaks, 0.1)
    except ValueError:
        continue
    raise SystemExit('bad peaks accepted')
"""
        for mode in ([], ['-O']):
            subprocess.run([sys.executable, *mode, '-c', test,
                            ROOT / 'training/verify_micro_parity.py'], check=True)

    def legacy(self, rows):
        class Serial:
            def __init__(self, **kw):
                self.rows = iter(rows)
                self.data = b''

            def __enter__(self):
                return self

            def __exit__(self, *args):
                pass

            def write(self, _):
                self.data = next(self.rows, b'')

            def read(self, _):
                data, self.data = self.data, b''
                return data

        with tempfile.TemporaryDirectory() as d:
            report = Path(d) / 'test.json'
            args = ['body-soak.py', '--port', 'FAKE', '--seconds', '120', '--out', str(report)]
            with patch.dict(sys.modules, {'usb_serial': types.SimpleNamespace(ConsoleSerial=Serial)}), \
                    patch.object(sys, 'argv', args), patch('time.monotonic', side_effect=range(200)), \
                    contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()), \
                    self.assertRaises(SystemExit) as exit_code:
                runpy.run_path(str(ROOT / 'tools/body-soak.py'), run_name='__main__')
            data = json.loads(report.read_text())
            self.assertEqual(exit_code.exception.code == 0, data['status'] == 'passed')
            return data['status']

    def test_diagnostic_requires_continuous_samples(self):
        rows = [f'diag: board=test uptime_ms={i} rx_errors=0 tx_errors=0 playback_gaps=0 internal=70000\n'.encode()
                for i in range(1, 120001, 30000)]
        self.assertEqual(self.legacy(rows), 'passed')
        for invalid in ([], rows[:1], [b'diag: board=test\n'] * 4, rows[:1] * 4,
                        rows[:3]+[rows[-1][:18]],
                        [r.replace(b'gaps=0', b'gaps=9') for r in rows]):
            self.assertEqual(self.legacy(invalid), 'failed')
