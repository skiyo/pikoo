#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Replay an evaluation-only set through the fixed, bundled Hi Pikoo detector."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

import numpy as np

from hi_pikoo_model import policy_metrics
from hi_pikoo_train import features_and_times, read_audio

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from check_wake_policy import BUILTIN_DIR, validate


def evaluate(manifest, micro):
    from streaming_runtime import interpreter, quantize

    model = BUILTIN_DIR / 'hi_pikoo.tflite'
    policy_path = BUILTIN_DIR / 'wake-policy.json'
    policy = validate(model, json.loads(policy_path.read_text()))
    engine = interpreter(model)
    engine.allocate_tensors()
    inp, out = engine.get_input_details()[0], engine.get_output_details()[0]
    scale, zero = out['quantization']
    rows = json.loads(manifest.read_text())
    if not rows or {row['label'] for row in rows} != {0, 1}:
        raise ValueError('Include positive and negative evaluation samples')
    root = manifest.resolve().parent
    cases, seen = [], set()
    with tempfile.TemporaryDirectory() as folder:
        features = Path(folder)/'input.int8'
        trace = Path(folder)/'output.raw'
        for row in rows:
            path = (root / row['path']).resolve()
            if row.get('split') != 'test' or not path.is_relative_to(root):
                raise ValueError('Use test-only paths within the private manifest directory')
            digest = hashlib.sha256(path.read_bytes()).hexdigest()
            if digest in seen or row.get('sha256') != digest:
                raise ValueError('Duplicate or incorrect recording hash')
            seen.add(digest)
            x, times = features_and_times(read_audio(path))
            n = len(x) // 3
            if n < policy['rolling']:
                raise ValueError('Clip too short for one decision')
            end = row.get('completion_ms')
            if row['label'] and (not isinstance(end, (int, float)) or not 0 < end <= times[-1]):
                raise ValueError('Annotate the positive phrase end in milliseconds')
            features.write_bytes(quantize(x[:3*n], *inp['quantization']).tobytes())
            subprocess.run([str(micro.resolve()), str(model), str(features),
                            '--trace-output', str(trace)], check=True, stdout=subprocess.PIPE)
            raw = np.fromfile(trace, dtype=out['dtype']).reshape(3, n)
            if not np.all(raw == raw[0]):
                raise ValueError('Native reset results differ')
            cases.append({'label': row['label'], 'cohort': row.get('cohort', 'targets'),
                          'probabilities': (raw[0].astype(np.float32)-zero)*scale,
                          'times_ms': times[2::3], 'completion_ms': end})
    return {'model_sha256': policy['model_sha256'],
            'policy_sha256': hashlib.sha256(policy_path.read_bytes()).hexdigest(),
            'host_replay_only': True, 'negative_clips': sum(not c['label'] for c in cases),
            'metrics': policy_metrics(cases, policy['rolling'], policy['threshold'])}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ('manifest', 'micro-check', 'output'):
        parser.add_argument('--' + option, type=Path, required=True)
    args = parser.parse_args()
    report = evaluate(args.manifest, args.micro_check)
    with args.output.open('x') as dest:
        json.dump(report, dest, indent=2)
