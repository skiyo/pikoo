#!/usr/bin/env python3
"""Package only a model-free Core build with checksums and board metadata."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile
import zipfile

from device import BOARDS, build_files, build_marker
from wake_distribution import CORE, check_image

ROOT = Path(__file__).resolve().parents[1]


def component_licenses(description):
    """Include the SDK notice and component licenses, including vendored libraries."""
    licenses = {}
    idf = Path(description['idf_path'])
    if not idf.is_absolute():
        raise ValueError('Expected an absolute ESP-IDF path')
    licenses['licenses/esp-idf/LICENSE'] = (idf / 'LICENSE').read_bytes()
    for name, directory in zip(description['build_components'],
                               description['build_component_paths'], strict=True):
        # ESP-IDF terminates both lists with an empty entry. Path('') is the caller's cwd.
        if not name and not directory:
            continue
        path = Path(directory)
        if not path.is_absolute() or name in ('', '.', '..') or Path(name).name != name:
            raise ValueError('Invalid ESP-IDF component metadata')
        for file in path.rglob('*'):
            if file.stem.lower() not in ('license', 'licenses', 'copying', 'notice'):
                continue
            relative = file.relative_to(path)
            if {'tests', 'test', 'examples', 'contrib', 'framework'}.intersection(relative.parts):
                continue
            if file.is_file() and not file.is_symlink():
                licenses[f'licenses/{name}/{relative.as_posix()}'] = file.read_bytes()
    return licenses


def package(build, board, dest):
    if board != CORE:
        raise ValueError('Only the model-free Core build can be packaged')
    images, _ = build_files(build, board)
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
    for contents in files.values():
        check_image(board, marker['extensions'], contents)
    files.update(component_licenses(description))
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
