#!/usr/bin/env python3
"""Package Core or an explicitly selected, detector-free Audio Board image."""
import argparse
import hashlib
import json
from pathlib import Path
import posixpath
import re
import subprocess
import tempfile
import zipfile

from device import BOARDS, ROUND_BOARD, build_files, build_marker, validate_layout
from wake_distribution import CORE, check_no_wake, verify

ROOT = Path(__file__).resolve().parents[1]
ROUND_FILES = {
    0: 'bootloader/bootloader.bin',
    0x8000: 'partition_table/partition-table.bin',
    0x20000: 'pikoo.bin',
    0x620000: 'srmodels/srmodels.bin',
}
USB_TOOLS = ('device.py', 'hardware_profiles.py', 'monitor_control.py',
             'configure.py', 'local-agent-usb.py', 'usb_serial.py')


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
            if file.stem.lower() not in ('license', 'licenses', 'copying', 'notice', 'license-ofl'):
                continue
            relative = file.relative_to(path)
            if {'tests', 'test', 'test_apps', 'examples', 'contrib', 'framework'}.intersection(relative.parts):
                continue
            if file.is_file() and not file.is_symlink():
                licenses[f'licenses/{name}/{relative.as_posix()}'] = file.read_bytes()
        if name == 'espressif__esp_h264':
            # The upstream software codec notices are in the bundled headers.
            for header in ('openh264_inc/codec_api.h', 'tinyh264_inc/h264bsd_decoder.h'):
                raw = (path / 'sw/libs' / header).read_bytes()
                notice, end, _ = raw.partition(b'*/')
                if not end or b'Copyright' not in notice:
                    raise ValueError('Missing codec notice')
                licenses[f'licenses/{name}/{header.split("/")[0]}/NOTICE'] = notice + end + b'\n'
    return licenses


def guide(name, commit):
    """Preserve local language links and resolve the other references at the exact commit."""
    def target(match):
        ref = match[1]
        if ref.startswith(('https://', 'http://', '#')):
            return match[0]
        if ref in ('quick-install.md', 'quick-install.zh-CN.md'):
            return '](' + ref.replace('quick-install', 'README') + ')'
        path = posixpath.normpath(posixpath.join(posixpath.dirname(name), ref))
        if path.startswith('examples/') or path in ('THIRD_PARTY.md', 'THIRD_PARTY.zh-CN.md', 'LICENSE', 'NOTICE'):
            return f']({path})'
        route = 'tree' if (ROOT / path.split('#')[0]).is_dir() else 'blob'
        return f'](https://github.com/skiyo/pikoo/{route}/{commit}/{path})'
    return re.sub(r'\]\(([^)]+)\)', target, (ROOT / name).read_text(encoding='utf-8')).encode()


def round_install_files(build, files, images, table, commit):
    validate_layout(table)
    if {offset: p.relative_to(build).as_posix() for offset, p in images} != ROUND_FILES or len(images) != len(ROUND_FILES):
        raise ValueError('Unexpected Audio Board flash file set')
    if files[ROUND_FILES[0x620000]] != bytes(4):
        raise ValueError('Expected an empty speech model table')
    for name in ('pikoo.bin.identity', 'pikoo-dependencies.lock'):
        files[name] = (build / name).read_bytes()
    for name in USB_TOOLS:
        files['tools/' + name] = (ROOT / 'tools' / name).read_bytes()
    for path in sorted((ROOT / 'firmware/boards').glob('*.json')):
        files[path.relative_to(ROOT).as_posix()] = path.read_bytes()
    for name in ('VERSION', 'examples/AGENT.example.md', 'examples/device.video.example.json',
                 'examples/device.example.json'):
        files[name] = (ROOT / name).read_bytes()
    for lang in ('', '.zh-CN'):
        files[f'README{lang}.md'] = guide(f'docs/quick-install{lang}.md', commit)
        files[f'THIRD_PARTY{lang}.md'] = guide(f'THIRD_PARTY{lang}.md', commit)
    files['requirements.txt'] = b'esptool==4.12.0\npyserial==3.5\n'
    for name in ('LICENSE-OFL.txt', 'NOTICE.txt'):
        files['licenses/unifont/' + name] = (ROOT / 'firmware/plugins/display/fonts' / name).read_bytes()
    for key in ('espressif__esp_peer/LICENSE', 'espressif__esp_h264/LICENSE',
                'espressif__esp_libsrtp/LICENSE', 'espressif__esp-sr/LICENSE',
                'espressif__esp_new_jpeg/LICENSE', 'chunlinboss__esp_sqlite3/LICENSES.md'):
        if not files.get('licenses/' + key):
            raise ValueError(f'Missing required notice {key}')


def package(build, board, dest, *, no_wake=False):
    if (board, no_wake) not in ((CORE, False), (ROUND_BOARD, True)):
        raise ValueError('Use the model-free Core build or Audio Board with --no-wake')
    build = build.resolve()
    report = verify(build, board, no_wake=no_wake)
    images, table = build_files(build, board)
    marker = build_marker(build, board)
    description = json.loads((build/'project_description.json').read_text())
    manifest = {
        **marker,
        **report,
        'version': description['project_version'],
        'source_commit': subprocess.check_output(
            ['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip(),
        'verification': 'ESP-IDF build, profile, dependency and Flash layout checks',
        'hardware_verification': 'pending',
        'nvs_included': False,
    }
    files = {image.relative_to(build).as_posix(): image.read_bytes() for _, image in images}
    for contents in files.values():
        check_no_wake(contents)
    # Verify the running version in the image, not only CMake's description.
    app = files['pikoo.bin']
    if (app[32:36] != bytes.fromhex('3254cdab') or app[48:80].split(b'\0')[0] != manifest['version'].encode()
            or app[80:112].split(b'\0')[0] != b'pikoo'):
        raise ValueError('ESP application descriptor does not match this release')
    files.update(component_licenses(description))
    description = {key: description[key] for key in ('project_name', 'project_version', 'target')}
    files['project_description.json'] = (json.dumps(description) + '\n').encode()
    for name in ('flasher_args.json', 'pikoo-board.json'):
        files[name] = (build/name).read_bytes()
    for name in ('LICENSE', 'NOTICE', 'THIRD_PARTY.md'):
        files[name] = (ROOT/name).read_bytes()
    if board == ROUND_BOARD:
        round_install_files(build, files, images, table, manifest['source_commit'])
    files['release-manifest.json'] = (json.dumps(manifest, indent=2) + '\n').encode()
    files['SHA256SUMS'] = ''.join(
        f'{hashlib.sha256(value).hexdigest()}  {name}\n'
        for name, value in sorted(files.items())
    ).encode()
    dest.mkdir(parents=True, exist_ok=True)
    output = dest/f'pikoo-{board}-{manifest["version"]}.zip'
    with tempfile.NamedTemporaryFile(dir=dest) as tmp:
        with zipfile.ZipFile(tmp, 'w', zipfile.ZIP_DEFLATED) as archive:
            for name, value in sorted(files.items()):
                info = zipfile.ZipInfo(name)
                info.compress_type = zipfile.ZIP_DEFLATED
                info.external_attr = 0o100644 << 16
                archive.writestr(info, value)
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
    parser.add_argument('--no-wake', action='store_true',
                        help='Only for the public Audio Board video build')
    args = parser.parse_args()
    package(args.build, args.board, args.output, no_wake=args.no_wake)
