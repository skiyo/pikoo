"""Discover only this project's registered USB monitor; never kill processes."""
import hashlib
import json
import os
from pathlib import Path
import socket
import stat

ROOT = Path(__file__).resolve().parents[1]


def registry_path(port):
    private = Path(os.environ.get('PIKOO_PRIVATE_DIR', str(Path.home()/'.config/pikoo')))
    return private/('monitor-'+hashlib.sha256(port.encode()).hexdigest()[:12]+'.json')


def registered_socket(port):
    path = registry_path(port)
    if not path.exists():
        return None
    record = json.loads(path.read_text())
    if record.get('port') != port or record.get('project') != str(ROOT):
        raise RuntimeError('USB monitor belongs to another project. Close it explicitly before proceeding.')
    target = Path(record['socket'])
    if not target.exists():
        return None
    info=target.stat()
    if info.st_uid != os.getuid() or not stat.S_ISSOCK(info.st_mode) or info.st_mode & 0o077:
        raise RuntimeError('USB monitor must be a private socket owned by this user.')
    return target


commands={'status','power status','power stats','session trace','wake test on','wake test off','wake capture','wake trace','tx hold','wake','stop','end','mute','unmute','tone','volume low','volume normal','volume higher','volume louder','volume full','rotate 90','rotate 270'}
commands.update({'perf status','heap status','tasks status','audio stats','network stats','storage stats','camera stats'})
commands.update({'eyes freeze','eyes resume'})
commands.update({'files status','files inspect','files enable','files off','files list','memory check','memory check --deep','memory tasks','memory status','memory list','memory episodes','memory auto on','memory auto off'})
commands.update(f'volume {db}' for db in range(-50,1))

commands.update({'agent capabilities', 'agent state', 'display sample', 'display review',
                 'touch check', 'touch calibrate', 'touch trace', 'touch stop', 'button check', 'button check off', 'rgb status',
                 'rotate 0', 'rotate 180'})
video_checks={'video check','video route','video link','video card 224','video card 320'}
commands.update(video_checks)
RECEIPTS = ('PIKOO_VIDEO ', 'PIKOO_RUNTIME ', 'PIKOO_POWER ', 'PIKOO_FILES ', 'PIKOO_SESSION ', 'PIKOO_EXTENSIONS ', 'PIKOO_AGENT_MEMORY ', 'PIKOO_AGENT_REPLY ',
            'PIKOO_BODY_RESULT ', 'PIKOO_DEVICE ', 'PIKOO_TOUCH ',
            'PIKOO_SCREEN_TOUCH ', 'PIKOO_CALIBRATION ', 'PIKOO_BUTTON ', 'PIKOO_RGB ')


def supported(value):
    return (0 < len(value.encode()) <= 511 and not any(c in value for c in '\r\n\0')
            and (value in commands or value.startswith(
                ('agent ask ', 'agent memory ', 'body ', 'extension ', 'rgb test ',
                 'files finish ', 'files list ', 'memory tasks ', 'memory episodes ', 'memory search ', 'memory forget ', 'memory list '))))


def diagnostic(line):
    return line.startswith(RECEIPTS) or any(tag in line for tag in ('diag:', 'wake:', 'pikoo:'))


def wait_seconds(value):
    if value in video_checks:
        return 30 if value=='video check' else 98
    # Up to 15 s to join Wi-Fi, 60 s for weather and a short serial margin.
    if value.startswith('agent ask '):
        return 80
    if value == 'touch calibrate':
        return 63
    if value == 'touch trace':
        return 33
    if value in ('memory check', 'memory check --deep'):
        return 65
    if value.startswith(('agent memory ', 'memory forget ', 'memory auto ')):
        return 20  # 15 s for a FULL-sync commit plus the serial receipt.
    if value == 'files inspect' or value.startswith('files finish '):
        return 65
    if value.startswith(('files list', 'memory episodes', 'memory tasks', 'memory search ')):
        return 12  # A full 48 KiB snapshot takes over four seconds at 115200 baud.
    return 16 if value == 'button check' else 3


def command(target, value):
    if value != 'close-monitor' and not supported(value):
        raise ValueError('Unsupported USB monitor command')
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as client:
        client.settimeout(3)
        client.connect(str(target))
        client.sendall((value+'\n').encode())
        with client.makefile('rb') as stream:
            result = json.loads(stream.readline(262144))
        if result.get('error'):
            raise ValueError(result['error'])
        return result
