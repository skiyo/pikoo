#!/usr/bin/env python3
# Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
"""Check tracked publication artifacts, model integrity and Markdown links.

This technical check neither grants model/data rights nor certifies hardware.
Use a redacted full-history secret scanner in addition to this check.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess

from public_prompts import PUBLIC_PROMPTS
from check_wake_policy import validate

RELEASE_MODEL = 'models/hi-pikoo'
TRIAL_MODEL = 'models/hi-pikoo-20261211'
REVIEWED_WEIGHTS = {
    f'{RELEASE_MODEL}/hi_pikoo.tflite',
    f'{RELEASE_MODEL}/checkpoint.weights.h5',
    f'{TRIAL_MODEL}/hi_pikoo.tflite',
}
AUDIO={'.wav','.pcm','.aiff','.mp3','.m4a','.flac'}
SECRETS=[
    ('private_key',re.compile(rb'(?m)^\s*-----BEGIN (?:RSA |EC |OPENSSH )?PRIVATE KEY-----')),
    ('openai_key',re.compile(rb'\bsk-(?:proj-|svcacct-)?[A-Za-z0-9_-]{40,}')),
    ('github_token',re.compile(rb'\b(?:gh[pousr]_[A-Za-z0-9]{30,}|github_pat_[A-Za-z0-9_]{40,})')),
    ('huggingface_token',re.compile(rb'\bhf_[A-Za-z0-9]{30,}')),
]

def check_file(name,data):
    p=Path(name);issues=[]
    def issue(kind):issues.append({'file':name,'kind':kind})
    if p.suffix.lower() in AUDIO and PUBLIC_PROMPTS.get(name)!=hashlib.sha256(data).hexdigest():
        issue('private_or_generated_artifact')
    if (name.endswith('.nvs.bin') or p.name in ('factory-full.bin','before-full.bin')
        or p.name in ('USER.md','MEMORY.md') or p.name.startswith('.env') and p.name!='.env.example'
        or any(part in ('node_modules','managed_components','__pycache__','private') for part in p.parts)):
        issue('private_or_generated_artifact')
    if (p.suffix=='.tflite' or name.endswith('.weights.h5')) and name not in REVIEWED_WEIGHTS:issue('unreviewed_weights')
    for kind,pattern in SECRETS:
        if pattern.search(data):issue(kind)
    if name.startswith('examples/') and p.suffix=='.json':
        try:
            def visit(value):
                if isinstance(value,dict):
                    for key,item in value.items():
                        if key in ('api_key','password','token','proxy_basic') and (not isinstance(item,str) or item and not re.fullmatch(r'YOUR_[A-Z0-9_]+',item)):issue('nonplaceholder_example_secret')
                        visit(item)
                elif isinstance(value,list):
                    for item in value:visit(item)
            visit(json.loads(data))
        except (ValueError,UnicodeError):issue('invalid_example_json')
    return issues

def check_model(root, name=RELEASE_MODEL):
    folder = root / name
    issues = []
    trial = name == TRIAL_MODEL
    required = {'hi_pikoo.tflite', 'LICENSE.md', 'ATTRIBUTION.md', 'MODEL_CARD.md',
                'MODEL_CARD.zh-CN.md', 'wake-policy.json', 'distribution-status.json'}
    if trial:
        required.update({'PERMISSION.md', 'bench.json'})
    else:
        required.update({'checkpoint.weights.h5', 'model-config.json'})
    listed = set()
    for line in (folder/'SHA256SUMS').read_text().splitlines():
        expected, filename = line.split('  ', 1)
        path = folder / filename
        if (Path(filename).name != filename or not path.is_file()
                or hashlib.sha256(path.read_bytes()).hexdigest() != expected):
            issues.append({'file': f'{name}/{filename}', 'kind': 'checksum_mismatch'})
        listed.add(filename)
    if not required.issubset(listed):
        issues.append({'file': f'{name}/SHA256SUMS', 'kind': 'incomplete_model_checksums'})

    policy = json.loads((folder/'wake-policy.json').read_text())
    model = folder/'hi_pikoo.tflite'
    if not model.is_file() or hashlib.sha256(model.read_bytes()).hexdigest() != policy['model_sha256']:
        issues.append({'file': f'{name}/hi_pikoo.tflite', 'kind': 'policy_hash_mismatch'})
    elif trial:
        status = json.loads((folder/'distribution-status.json').read_text())
        bench = json.loads((folder/'bench.json').read_text())
        try:
            validate(model, policy, allow_trial=True)
        except ValueError:
            issues.append({'file': f'{name}/wake-policy.json', 'kind': 'invalid_trial_policy'})
        if (policy['development_passed'] is not False or status.get('status') != 'maintainer_confirmed'
                or status.get('applies_to') != ['hi_pikoo.tflite']
                or status.get('clearance_evidence') != ['PERMISSION.md']
                or status.get('release_eligible') is not False
                or policy['model_sha256'] not in (folder/'PERMISSION.md').read_text()
                or status.get('model_sha256') != policy['model_sha256']
                or bench.get('model_sha256') != policy['model_sha256']
                or bench.get('policy') != {k: policy[k] for k in ('rolling', 'threshold')}):
            issues.append({'file': name, 'kind': 'trial_identity_mismatch'})
    return issues

def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--root',type=Path,default=Path(__file__).resolve().parents[1]);args=ap.parse_args();root=args.root.resolve()
    files=subprocess.check_output(['git','ls-files','-z'],cwd=root).decode().split('\0')[:-1];issues=[]
    for name in files:
        p=root/name
        if not p.is_file():issues.append({'file':name,'kind':'missing_tracked_file'});continue
        data=p.read_bytes();issues.extend(check_file(name,data))
        if p.suffix=='.md':
            for link in re.findall(r'\]\(([^)]+)\)',data.decode(errors='replace')):
                link=link.split(' "')[0].strip('<>');target=link.split('#')[0]
                if target and not re.match(r'^[A-Za-z][\w+.-]*:',target) and not (p.parent/target).exists():issues.append({'file':name,'kind':'broken_local_link'})
    issues.extend(check_model(root))
    issues.extend(check_model(root, TRIAL_MODEL))
    status=json.loads((root/'models/hi-pikoo/distribution-status.json').read_text())
    print(json.dumps({'tracked_files':len(files),'technical_publication_check':'failed' if issues else 'passed','issues':issues,'model_distribution_status':status['status'],'board_acceptance':'separate review required'},ensure_ascii=False))
    return bool(issues)
if __name__=='__main__':raise SystemExit(main())
