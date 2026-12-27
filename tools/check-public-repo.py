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
from plugin_catalog import discover
from check_wake_policy import BUILTIN_SHA256, validate

MODEL = 'models/hi-pikoo'
REVIEWED_WEIGHTS = {f'{MODEL}/hi_pikoo.tflite'}
MODEL_FILES = {'hi_pikoo.tflite', 'wake-policy.json', 'README.md', 'README.zh-CN.md',
               'MODEL_CARD.md', 'MODEL_CARD.zh-CN.md', 'LICENSE.md', 'ATTRIBUTION.md',
               'PERMISSION.md', 'distribution-status.json'}
AUDIO={'.wav','.pcm','.aiff','.mp3','.m4a','.flac'}
SECRETS=[
    ('private_key',re.compile(rb'(?m)^\s*-----BEGIN (?:RSA |EC |OPENSSH )?PRIVATE KEY-----')),
    ('openai_key',re.compile(rb'\bsk-(?:proj-|svcacct-)?[A-Za-z0-9_-]{40,}')),
    ('provider_key',re.compile(rb'\bsk-[A-Fa-f0-9]{32}\b')),
    ('github_token',re.compile(rb'\b(?:gh[pousr]_[A-Za-z0-9]{30,}|github_pat_[A-Za-z0-9_]{40,})')),
    ('huggingface_token',re.compile(rb'\bhf_[A-Za-z0-9]{30,}')),
]

def check_file(name,data):
    p=Path(name);issues=[]
    def issue(kind):issues.append({'file':name,'kind':kind})
    if p.suffix.lower() in AUDIO and PUBLIC_PROMPTS.get(name)!=hashlib.sha256(data).hexdigest():
        issue('private_or_generated_artifact')
    if (name.endswith('.nvs.bin') or p.name in ('factory-full.bin','before-full.bin')
        or p.name in ('USER.md','MEMORY.md','AGENT.md') or p.name.startswith('.env') and p.name!='.env.example'
        or any(part in ('node_modules','managed_components','__pycache__','private') for part in p.parts)):
        issue('private_or_generated_artifact')
    if p.suffix.lower() in {'.tflite', '.keras', '.h5', '.onnx', '.pt', '.ckpt'} and name not in REVIEWED_WEIGHTS:
        issue('unreviewed_weights')
    if (p.suffix.lower() in {'.log', '.pem', '.key', '.jsonl', '.npz', '.npy', '.bak', '.zip', '.elf', '.db', '.db-wal', '.db-shm', '.db-journal', '.pikoo3', '.pikoo4'}
            or data.startswith((b'PIKOO3-SHA256 ', b'PIKOO4-SHA256 ', b'PIKOO3\n', b'PIKOO4\n'))
            or (p.suffix.lower() == '.bin' and name != 'firmware/plugins/display/fonts/pikoo_photo_font.bin')
            or p.name in {'device.json', 'credentials.json', 'snapshot.json', 'backup.json', 'family.json', 'family-v2.json'}
            or any(part in ('backups', 'recordings', 'runs') for part in p.parts)):
        issue('private_or_generated_artifact')
    if ((name.startswith('models/') and (p.parent != Path(MODEL) or p.name not in MODEL_FILES | {'SHA256SUMS'}))
            or name.startswith(('docs/releases/', 'docs/migration.', 'training/policies/'))
            or name in ('docs/verification.json', 'docs/body-verification.md', '.github/workflows/release.yml')):
        issue('unexpected_publication_file')
    if name.startswith(('firmware/', 'sdk/', 'docs/')) and p.suffix in {'.cpp', '.hpp', '.inc', '.md', '.cmake', '.txt'}:
        if re.search(rb'\b(family_memory|PIKOO_ALLOW_TRIAL_WAKE|nihao_pikoo|PIKOO_WAKE_VETO)\b',data):
            issue('retired_interface')
    if re.search(rb'(?:/Users/|[A-Z]:\\Users\\)[\w.-]+[/\\]', data) and b'\0' not in data[:4096]:
        issue('personal_path')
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

def check_model(root):
    folder = root / MODEL
    try:
        entries = {}
        for line in (folder/'SHA256SUMS').read_text().splitlines():
            sha, name = line.split('  ', 1)
            if name not in MODEL_FILES or name in entries or sha != hashlib.sha256((folder/name).read_bytes()).hexdigest():
                raise ValueError('Checksum entry mismatch')
            entries[name] = sha
        if set(entries) != MODEL_FILES:
            raise ValueError('Incomplete checksums')
        model = folder/'hi_pikoo.tflite'
        if entries[model.name] != BUILTIN_SHA256 or model.stat().st_size != 516016:
            raise ValueError('Model identity mismatch')
        validate(model, json.loads((folder/'wake-policy.json').read_text()))
        status = json.loads((folder/'distribution-status.json').read_text())
        if (status.get('status') != 'maintainer_confirmed'
                or status.get('model_sha256') != BUILTIN_SHA256
                or status.get('release_eligible') is not False
                or status.get('applies_to') != [model.name]
                or status.get('clearance_evidence') != ['PERMISSION.md']
                or BUILTIN_SHA256 not in (folder/'PERMISSION.md').read_text()):
            raise ValueError('Missing or mismatched weight permission')
    except (ValueError, KeyError, OSError, TypeError, AttributeError):
        return [{'file': MODEL, 'kind': 'invalid_model_manifest_or_policy'}]
    return []


def check_plugins(root, files):
    """Reject catalogs that work locally only because of untracked sources."""
    tracked = set(files)
    issues = []
    for roots in (('firmware/core', 'firmware/plugins'), ('examples/plugins',)):
        try:
            modules = discover([root / path for path in roots], -24)
        except (ValueError, OSError):
            issues.append({'file': ', '.join(roots), 'kind': 'invalid_plugin_catalog'})
            continue
        for folder, _, _ in modules.values():
            for name in ('plugin.json', 'SKILL.md', 'plugin.hpp'):
                path = folder / name
                relative = path.relative_to(root).as_posix()
                if path.is_file() and relative not in tracked:
                    issues.append({'file': relative, 'kind': 'untracked_plugin_file'})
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
    issues.extend(check_plugins(root, files))
    expected = {f'{MODEL}/{name}' for name in MODEL_FILES | {'SHA256SUMS'}}
    if not expected.issubset(files):
        issues.append({'file': MODEL, 'kind': 'untracked_model_files'})
    print(json.dumps({'tracked_files':len(files),'technical_publication_check':'failed' if issues else 'passed','issues':issues,'firmware_distribution':'Core and Audio Board without wake','board_acceptance':'separate review required'},ensure_ascii=False))
    return bool(issues)
if __name__=='__main__':raise SystemExit(main())
