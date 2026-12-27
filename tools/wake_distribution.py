# SPDX-License-Identifier: Apache-2.0
"""Check local build identity. No packaging or device access."""
import argparse
from hashlib import sha256
import json
from pathlib import Path

from check_wake_policy import BUILTIN_DIR, BUILTIN_SHA256, validate
from device import BOARDS, ROOT, ROUND_BOARD, build_files, build_marker
from hardware_profiles import load_profile

GAINS = {'waveshare-dualeye-1.28': -24, 'waveshare-audio-v1.1': -6}
CORE = 'esp32s3-core'


def check_no_wake(data):
    model = (BUILTIN_DIR / 'hi_pikoo.tflite').read_bytes()
    policy = sha256((BUILTIN_DIR / 'wake-policy.json').read_bytes()).hexdigest().encode()
    if model in data or BUILTIN_SHA256.encode() in data or policy in data or b'TFL3' in data:
        raise ValueError('Unexpected wake weights or policy in public image')


def check_image(board, extensions, app, *, no_wake=False):
    if no_wake:
        if board != ROUND_BOARD or set(extensions) != set(load_profile(ROUND_BOARD)['extensions']) - {'wake'}:
            raise ValueError('Expected the Audio Board video profile without wake')
        check_no_wake(app)
        if b'pikoo-k1-live-v2\0' not in app or b'pikoo-k1-qvga-v2\0' in app:
            raise ValueError('Only the standard K1 video image can be distributed')
        check_profile(board, app, True)
        if f'mode gain_db with value {GAINS[board]}.'.encode() not in app:
            raise ValueError('Unexpected Audio Board gain')
        return {'default_gain_db': GAINS[board], 'wake_included': False}
    model = BUILTIN_DIR/'hi_pikoo.tflite'
    binary = model.read_bytes()
    if board == CORE:
        if 'wake' in extensions or binary in app or BUILTIN_SHA256.encode() in app:
            raise ValueError('Unexpected wake model in Core build')
        return {}
    if board not in GAINS or not {'wake', 'volume', 'audio'}.issubset(extensions):
        raise ValueError('Expected a default voice board build')
    policy = (BUILTIN_DIR/'wake-policy.json').read_bytes()
    validate(model, json.loads(policy))
    digest = sha256(policy).hexdigest()
    if (app.count(binary) != 1 or BUILTIN_SHA256.encode()+b'\0' not in app
            or digest.encode()+b'\0' not in app):
        raise ValueError('Embedded wake model or policy identity mismatch')
    gain = GAINS[board]
    if f'mode gain_db with value {gain}.'.encode() not in app:
        raise ValueError('Volume skill does not match the board default')
    return {'model_sha256': BUILTIN_SHA256, 'policy_sha256': digest,
            'default_gain_db': gain, 'model_bytes': len(binary)}


def check_dependencies(expected, actual):
    """Compare resolved components independently of the registry mirror and YAML formatting."""
    def pins(lock):
        return {name: (entry['version'], entry.get('component_hash'))
                for name, entry in lock['dependencies'].items()}

    pinned, resolved = pins(expected), pins(actual)
    changed = sorted(name for name in pinned.keys() | resolved.keys()
                     if pinned.get(name) != resolved.get(name))
    if changed or expected['target'] != actual['target']:
        raise ValueError('Board dependency mismatch: ' + (', '.join(changed) or 'target'))
    return len(resolved)


def check_profile(board, app, live_video):
    if live_video and board != 'waveshare-audio-v1.1':
        raise ValueError('Live video requires Audio Board')
    if any((marker in app) != live_video for marker in (b'rtc_sharing\0', b'video link\0')):
        raise ValueError('Unexpected video profile in application')


def verify(build, board, live_video=None, *, no_wake=False):
    import yaml  # Provided by the ESP-IDF component manager.

    if live_video is None:
        live_video = board == 'waveshare-audio-v1.1'
    ext = build_marker(build, board)['extensions']
    suffix = '-video' if live_video else ''
    if no_wake:
        if not live_video or board != ROUND_BOARD or 'wake' in ext:
            raise ValueError('--no-wake requires the Audio Board video build without wake')
        suffix = '-video-no-wake'
    if (not live_video and board == 'waveshare-audio-v1.1' and 'camera' not in ext
            and {'audio', 'wake'}.issubset(ext)):
        suffix = '-voice'
    locked = check_dependencies(
        yaml.safe_load((ROOT / 'firmware' / 'boards' / (board + suffix + '.lock')).read_text()),
        yaml.safe_load((build / 'pikoo-dependencies.lock').read_text()))
    files, table = build_files(build, board)
    version = json.loads((build/'project_description.json').read_text())['project_version']
    if version != (ROOT/'VERSION').read_text().strip():
        raise ValueError('Expected firmware version from VERSION')
    factory = table['factory']
    app = next(path.read_bytes() for addr, path in files if addr == factory['offset'])
    check_profile(board, app, live_video)
    return {'board': board, 'firmware_version': version, 'app_sha256': sha256(app).hexdigest(),
            'app_bytes': len(app), 'free_bytes': factory['size'] - len(app),
            'locked_components': locked, 'offline_qualified': False,
            **check_image(board, ext, app, no_wake=no_wake)}


def parse_args(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--board', required=True, choices=BOARDS)
    parser.add_argument('--build', required=True, type=Path)
    parser.add_argument('--no-wake', action='store_true',
                        help='Check the public Audio Board video profile without the detector')
    profile = parser.add_mutually_exclusive_group()
    profile.add_argument('--live-video', action='store_true')
    profile.add_argument('--no-live-video', action='store_false', dest='live_video',
                         help='Require a deliberately trimmed image without video')
    parser.set_defaults(live_video=None)
    return parser.parse_args(argv)


if __name__ == '__main__':
    args = parse_args()
    print(json.dumps(verify(args.build, args.board, args.live_video, no_wake=args.no_wake), indent=2))
