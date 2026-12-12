#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Validate a frozen Hi Pikoo policy against its exact model before a build."""
import argparse
import hashlib
import json
import re
from pathlib import Path


def frontend_fingerprint():
    source = (Path(__file__).parents[1]/'firmware/plugins/wake/wake_model.cpp').read_text()
    config = source[source.index('cfg.window.size_ms'):source.index('if (!FrontendPopulateState')]
    return hashlib.sha256(re.sub(r'\s+', '', config).encode()).hexdigest()


BUILTIN_DIR = Path(__file__).resolve().parents[1] / 'models/hi-pikoo'
BUILTIN_SHA256 = 'ec3cb64b839d4761bc70189ed59886e2a0b81cf5cad5baa0bb800f534590a48f'


def validate(model, policy):
    if (policy.get('target') != 'hi-piku-piko-v2' or policy.get('schema_version') != 1
            or policy.get('accepted_names') != ['piku', 'piko']):
        raise ValueError('Expected the two Hi Pikoo pronunciations and policy schema 1')
    if hashlib.sha256(model.read_bytes()).hexdigest() != policy.get('model_sha256'):
        raise ValueError('Policy belongs to a different model')
    if policy.get('frontend') != {'sample_rate': 16000, 'feature_bins': 40,
        'window_ms': 30, 'feature_step_ms': 10, 'inference_step_ms': 30}:
        raise ValueError('Frontend configuration mismatch')
    builtin = policy['model_sha256'] == BUILTIN_SHA256
    if model.resolve() == (BUILTIN_DIR / 'hi_pikoo.tflite').resolve() and not builtin:
        raise ValueError('Unexpected built-in model identity')
    if not policy.get('candidate_frozen_at'):
        raise ValueError('A frozen model and policy are required')
    if builtin:
        if (policy.get('threshold') != 679 / 768 or policy.get('rolling') != 3
                or policy.get('threshold_source') != 'native-uint8-dev-grid'
                or any(policy.get(key) is not False for key in (
                    'development_passed', 'formal_goal_passed', 'sealed_test_passed',
                    'real_child_accepted', 'release_eligible'))):
            raise ValueError('Built-in detector settings or evaluation status changed')
    elif policy.get('development_passed') is not True:
        raise ValueError('A custom detector requires a matching DEV-qualified policy')
    rolling = policy.get('rolling')
    threshold = policy.get('threshold')
    if type(rolling) is not int or rolling not in (3, 5) or type(threshold) not in (int, float):
        raise ValueError('Invalid rolling window or threshold')
    if policy.get('threshold_source') == 'native-uint8-dev-grid':
        # Each native probability is an integer multiple of 1/256.
        steps = rolling * 256
        if not .52 <= threshold < .999 or threshold != round(threshold * steps) / steps:
            raise ValueError('Expected a quantized threshold on the native DEV grid')
    elif threshold not in (.8, .85, .9, .95):
        raise ValueError('Policy was not in the declared DEV grid')
    fingerprint = policy.get('frontend_fingerprint', '')
    if fingerprint != frontend_fingerprint():
        raise ValueError('Frontend fingerprint differs from this firmware')
    return policy


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--model', type=Path, required=True)
    p.add_argument('--policy', type=Path, required=True)
    p.add_argument('--output', type=Path, required=True)
    a = p.parse_args()
    result = validate(a.model, json.loads(a.policy.read_text()))
    a.output.write_text('#pragma once\n'
        f'#define PIKOO_WAKE_ROLLING {result["rolling"]}\n'
        f'#define PIKOO_WAKE_THRESHOLD {result["threshold"]}f\n'
        f'#define PIKOO_WAKE_STREAM_CONV {int(result["model_sha256"] == BUILTIN_SHA256)}\n'
        f'#define PIKOO_WAKE_MODEL_SHA256 "{result["model_sha256"]}"\n'
        f'#define PIKOO_WAKE_POLICY_SHA256 "{hashlib.sha256(a.policy.read_bytes()).hexdigest()}"\n')


if __name__ == '__main__':
    main()
