# SPDX-License-Identifier: Apache-2.0
"""Model clearance and identity checks for public firmware packages."""
import hashlib
import json
from pathlib import Path

from check_wake_policy import validate

PUBLIC_WAKE_DIR = Path('models/hi-pikoo')


def require_model_clearance(root):
    folder = root / PUBLIC_WAKE_DIR
    status = json.loads((folder / 'distribution-status.json').read_text())
    model = folder / 'hi_pikoo.tflite'
    evidence = status.get('clearance_evidence', [])
    permitted = status.get('status') in ('cleared', 'maintainer_confirmed')
    if (not permitted or not evidence
            or not all(Path(name).name == name and (folder / name).is_file()
                       for name in evidence)
            or status.get('model_sha256') != hashlib.sha256(model.read_bytes()).hexdigest()):
        raise ValueError(
            'Model redistribution permission is unresolved; public model/firmware packaging is blocked. '
            'See models/hi-pikoo/distribution-status.json')
    return evidence


def public_wake_files(root, application):
    evidence = require_model_clearance(root)
    folder = root / PUBLIC_WAKE_DIR
    model = folder / 'hi_pikoo.tflite'
    policy = (folder / 'wake-policy.json').read_bytes()
    model_digest = validate(model, json.loads(policy))['model_sha256']
    policy_digest = hashlib.sha256(policy).hexdigest()
    if (model.read_bytes() not in application
            or model_digest.encode() + b'\0' not in application
            or policy_digest.encode() + b'\0' not in application):
        raise ValueError('Application does not embed the published model/policy pair')
    documents = ('LICENSE.md', 'ATTRIBUTION.md', 'distribution-status.json', *evidence)
    files = {str(PUBLIC_WAKE_DIR / name): (folder / name).read_bytes()
             for name in documents}
    files[str(PUBLIC_WAKE_DIR / 'wake-policy.json')] = policy
    manifest = {
        'model_sha256': model_digest,
        'policy_sha256': policy_digest,
        'model_terms': str(PUBLIC_WAKE_DIR / 'LICENSE.md'),
    }
    return manifest, files
