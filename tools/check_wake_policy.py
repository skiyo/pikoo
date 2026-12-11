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


def validate(model, policy, allow_trial=False):
    targets = {'hi-piku-v1': ['piku'], 'hi-piku-piko-v2': ['piku', 'piko']}
    if policy.get('target') not in targets or policy.get('schema_version') != 1:
        raise ValueError('Unknown wake target/policy version')
    if policy['target'] != 'hi-piku-v1' and policy.get('accepted_names') != targets[policy['target']]:
        raise ValueError('Target pronunciation list mismatch')
    if hashlib.sha256(model.read_bytes()).hexdigest() != policy.get('model_sha256'):
        raise ValueError('Policy belongs to a different model')
    if policy.get('frontend') != {'sample_rate': 16000, 'feature_bins': 40,
        'window_ms': 30, 'feature_step_ms': 10, 'inference_step_ms': 30}:
        raise ValueError('Frontend configuration mismatch')
    trial = (allow_trial and policy.get('development_passed') is False and
        policy.get('trial_authorized') is True and policy.get('status') == 'best-available-unqualified-trial' and
        policy.get('release_eligible') is False and policy.get('formal_goal_passed') is False)
    if (policy.get('development_passed') is not True and not trial) or not policy.get('candidate_frozen_at'):
        raise ValueError('A frozen, DEV-qualified candidate is required')
    rolling = policy.get('rolling')
    threshold = policy.get('threshold')
    if type(rolling) is not int or rolling not in (3, 5) or type(threshold) not in (int, float):
        raise ValueError('Invalid rolling window or threshold')
    if policy.get('threshold_source') == 'native-uint8-dev-grid':
        # Each native probability is an integer multiple of 1/256.
        steps = rolling * 256
        if not trial or not .52 <= threshold < .999 or threshold != round(threshold * steps) / steps:
            raise ValueError('Expected an explicit trial with a native DEV grid threshold')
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
    p.add_argument('--allow-trial', action='store_true', help='Explicit best-available trial; does not mark DEV passed')
    a = p.parse_args()
    result = validate(a.model, json.loads(a.policy.read_text()), a.allow_trial)
    a.output.write_text('#pragma once\n'
        f'#define PIKOO_WAKE_ROLLING {result["rolling"]}\n'
        f'#define PIKOO_WAKE_THRESHOLD {result["threshold"]}f\n'
        f'#define PIKOO_WAKE_TRIAL {int(result.get("development_passed") is not True)}\n'
        f'#define PIKOO_WAKE_MODEL_SHA256 "{result["model_sha256"]}"\n'
        f'#define PIKOO_WAKE_POLICY_SHA256 "{hashlib.sha256(a.policy.read_bytes()).hexdigest()}"\n')


if __name__ == '__main__':
    main()
