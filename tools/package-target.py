#!/usr/bin/env python3
"""Package a board build for bench testing, with checksums and board metadata."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile
import zipfile

from device import BOARDS, build_files, build_marker
from wake_distribution import public_wake_files

ROOT = Path(__file__).resolve().parents[1]


def package(build, board, dest):
    images, table = build_files(build, board)
    build = build.resolve()
    marker = build_marker(build, board)
    description = json.loads((build/'project_description.json').read_text())
    manifest = {
        **marker,
        'version': description['project_version'],
        'source_commit': subprocess.check_output(
            ['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip(),
        'verification': 'ESP-IDF build and Flash layout check',
        'hardware_verification': 'pending',
        'nvs_included': False,
    }
    files = {image.relative_to(build).as_posix(): image.read_bytes() for _, image in images}
    if 'wake' in marker['extensions']:
        application = next((image for offset, image in images
                            if offset == table['factory']['offset']), None)
        if application is None:
            raise ValueError('Missing application image for wake firmware')
        wake_manifest, wake_files = public_wake_files(
            ROOT, files[application.relative_to(build).as_posix()])
        manifest.update(wake_manifest)
        files.update(wake_files)
    if 'camera' in marker['extensions']:
        fonts = ROOT/'firmware/plugins/display/fonts'
        for notice in ('LICENSE-OFL.txt', 'NOTICE.txt'):
            files[f'licenses/photo-font/{notice}'] = (fonts/notice).read_bytes()
    names = ('license', 'copying', 'notice')
    for name, directory in zip(description['build_components'], description['build_component_paths']):
        path = Path(directory)
        for license_file in path.iterdir():
            if license_file.is_file() and license_file.name.lower().startswith(names):
                files[f'licenses/{name}/{license_file.name}'] = license_file.read_bytes()
    description = {key: description[key] for key in ('project_name', 'project_version', 'target')}
    files['project_description.json'] = (json.dumps(description) + '\n').encode()
    for name in ('flasher_args.json', 'pikoo-board.json'):
        files[name] = (build/name).read_bytes()
    for name in ('LICENSE', 'NOTICE', 'THIRD_PARTY.md'):
        files[name] = (ROOT/name).read_bytes()
    files['release-manifest.json'] = (json.dumps(manifest, indent=2) + '\n').encode()
    files['SHA256SUMS'] = ''.join(
        f'{hashlib.sha256(value).hexdigest()}  {name}\n'
        for name, value in sorted(files.items())
    ).encode()
    dest.mkdir(parents=True, exist_ok=True)
    output = dest/f'pikoo-{board}-{manifest["version"]}.zip'
    with tempfile.NamedTemporaryFile(dir=dest) as tmp:
        with zipfile.ZipFile(tmp, 'w', zipfile.ZIP_DEFLATED) as archive:
            for name, value in files.items():
                archive.writestr(name, value)
        with zipfile.ZipFile(tmp) as archive:
            if (failure := archive.testzip()) is not None:
                raise ValueError(f'Failed to verify {failure}')
        tmp.seek(0)
        output.write_bytes(tmp.read())
    print(output)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, required=True)
    parser.add_argument('--board', choices=BOARDS, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    package(args.build, args.board, args.output)
