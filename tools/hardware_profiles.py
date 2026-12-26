# SPDX-License-Identifier: Apache-2.0
"""Resolve ESP32-S3 hardware profiles for the firmware, installer and simulator."""
import argparse
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
PROFILES = ROOT / 'firmware' / 'boards'
DEFAULT_BOARD = 'waveshare-dualeye-1.28'
FEATURES = ('wifi', 'button', 'audio', 'volume', 'wake', 'display', 'touch', 'rgb', 'sd', 'camera')
DRIVERS = {
    'microphone': {'es7210'}, 'speaker': {'es8311'},
    'expander': {'tca9555'}, 'button': {'gpio', 'tca9555'},
    'display': {'jd9853', 'gc9a01'}, 'touch': {'axs5106l'},
    'rgb': {'ws2812'}, 'sd': {'sdmmc'}, 'camera': {'ov5640'},
}
BUS_FIELDS = {
    'i2c': ('sda', 'scl'), 'i2s': ('mclk', 'bclk', 'ws', 'din', 'dout'),
    'spi': ('sck', 'mosi'),
}
GPIO = set(range(22)) | set(range(26, 49))
# The platform layout reserves native USB and the flash/Octal PSRAM signals.
RESERVED = {19, 20, *range(26, 38)}


def board_ids():
    return (DEFAULT_BOARD, *(p.stem for p in sorted(PROFILES.glob('*.json'))
                            if p.stem != DEFAULT_BOARD))


def load_profile(board, folder=PROFILES, *, simulation=False):
    if not re.fullmatch(r'[a-z0-9][a-z0-9.-]*', board):
        raise ValueError(f'Invalid hardware profile ID {board!r}')
    path = folder / f'{board}.json'
    if not path.is_file():
        raise ValueError(f'Unknown hardware profile {board}')
    profile = json.loads(path.read_text())
    if profile['id'] != board:
        raise ValueError(f'Profile ID must match {path.name}')
    validate(profile, simulation=simulation)
    return profile


def device_map(profile):
    """Normalize role bindings for single-button and camera-companion boards."""
    devices = dict(profile['devices'])
    if {'library_button', 'call_button'} & devices.keys():
        raise ValueError('Use buttons for the three-key layout')
    if 'buttons' not in devices:
        return devices
    keys = devices.pop('buttons')
    if 'button' in devices or not isinstance(keys, list) or not keys or profile['interaction'] != 'camera_companion':
        raise ValueError('Invalid buttons layout')
    for key in keys:
        if not isinstance(key, dict) or key.get('id') not in ('camera', 'library', 'call'):
            raise ValueError('Invalid button id')
        name = 'button' if key['id'] == 'camera' else key['id'] + '_button'
        if name in devices:
            raise ValueError('Duplicate button id')
        devices[name] = dict(key, role=key['id'])
    return devices


def validate(profile, *, simulation=False):
    if profile['platform'] != 'esp32s3' or profile['interaction'] not in ('companion', 'camera_companion'):
        raise ValueError('Unsupported platform or interaction preset')
    if not re.fullmatch(r'[a-z0-9][a-z0-9.-]*', profile['build_name']):
        raise ValueError('Invalid build directory name')
    if profile.get('default_wake_model') not in (None, 'hi-pikoo'):
        raise ValueError('Unknown default wake model')
    extensions, buses = profile['extensions'], profile['buses']
    devices = device_map(profile)
    if any(name not in FEATURES or type(enabled) is not bool for name, enabled in extensions.items()):
        raise ValueError('Unknown extension or invalid default')
    view = profile['display_view']
    if view not in ('none', 'eyes', 'status'):
        raise ValueError('Unsupported display view')
    expected_view = {'jd9853': 'status', 'gc9a01': 'eyes'}.get(
        devices.get('display', {}).get('driver'), 'none')
    if view != expected_view:
        raise ValueError('Display view must match the supported panel layout')
    pins, addresses, ports = {}, set(), set()

    def pin(number, owner):
        if type(number) is not int or number not in GPIO or number in RESERVED:
            raise ValueError(f'Unsupported GPIO {number} for {owner}')
        if number in pins:
            raise ValueError(f'GPIO {number} conflict: {pins[number]} and {owner}')
        pins[number] = owner

    def wire(value, owner):
        if 'gpio' in value:
            if set(value) - {'gpio', 'active_low'}:
                raise ValueError(f'Invalid GPIO binding for {owner}')
            pin(value['gpio'], owner)
        else:
            line = value.get('line')
            if (set(value) - {'expander', 'line', 'active_low'}
                    or value.get('expander') != 'expander' or 'expander' not in devices
                    or type(line) is not int or not 0 <= line < 16):
                raise ValueError(f'Invalid expander binding for {owner}')
            key = ('expander', line)
            if key in pins:
                raise ValueError(f'Expander line {line} conflict: {pins[key]} and {owner}')
            pins[key] = owner
        if type(value.get('active_low', False)) is not bool:
            raise ValueError(f'Invalid polarity for {owner}')

    def bus_ref(name, kind):
        if name not in buses or buses[name]['type'] != kind:
            raise ValueError(f'Missing {kind} bus {name!r}')

    def address(name, number):
        bus_ref(name, 'i2c')
        if type(number) is not int or not 8 <= number <= 119 or (name, number) in addresses:
            raise ValueError(f'Invalid or conflicting I2C address {number} on {name}')
        addresses.add((name, number))

    for name, bus in buses.items():
        kind, port = bus['type'], bus['port']
        valid_ports = (2, 3) if kind == 'spi' else (0, 1)
        if kind not in BUS_FIELDS or type(port) is not int or port not in valid_ports or (kind, port) in ports:
            raise ValueError(f'Invalid or duplicate bus controller for {name}')
        ports.add((kind, port))
        for signal in BUS_FIELDS[kind]:
            pin(bus[signal], f'{name}.{signal}')

    for name, spec in devices.items():
        if spec.get('driver') not in DRIVERS.get('button' if name in ('library_button', 'call_button') else name, ()):
            raise ValueError(f'Unknown driver {spec.get("driver")!r} for {name}')
        if name in ('expander', 'touch'):
            address(spec['bus'], spec['address'])
        if name in ('microphone', 'speaker'):
            address(spec['control'], spec['address'])
            bus_ref(spec['pcm'], 'i2s')
        if name == 'speaker':
            wire(spec['enable'], 'speaker.enable')
        if name in ('button', 'library_button', 'call_button'):
            roles = (name[:-7],) if name.endswith('_button') else ('primary', 'camera')
            if (spec.get('role') not in roles or not isinstance(spec.get('pin'), dict)
                    or (spec['role'] == 'camera' and profile['interaction'] != 'camera_companion')
                    or (
                    (spec['driver'] == 'gpio') != ('gpio' in spec['pin']))):
                raise ValueError('Invalid button role or driver binding')
            wire(spec['pin'], name)
        if name == 'display':
            bus_ref(spec['bus'], 'spi')
            pin(spec['dc'], 'display.dc')
            landscape = spec['driver'] == 'jd9853'
            geometry = (172, 320, 1) if landscape else (240, 240, 2)
            if (spec['width'], spec['height'], len(spec['panels'])) != geometry:
                raise ValueError('This display driver requires its supported panel layout')
            if spec['rotation'] not in ((0, 90, 180, 270) if landscape else (90, 270)):
                raise ValueError('Unsupported display rotation')
            if type(spec['clock_hz']) is not int or not 0 < spec['clock_hz'] <= 80000000:
                raise ValueError('Invalid display clock')
            for panel in spec['panels']:
                for key in ('cs', 'backlight'):
                    pin(panel[key], f'display.{key}')
                if not landscape and 'gpio' not in panel['reset']:
                    raise ValueError('GC9A01 panel reset requires GPIO')
                wire(panel['reset'], 'display.reset')
        if name == 'touch':
            wire(spec['reset'], 'touch.reset')
        if name == 'rgb':
            pin(spec['gpio'], 'rgb')
            if spec['pixels'] != 7:
                raise ValueError('The current ring renderer supports seven pixels')
        if name == 'sd':
            for key in ('clk', 'cmd', 'd0'):
                pin(spec[key], f'sd.{key}')
        if name == 'camera':
            if not isinstance(spec.get('hmirror', False), bool):
                raise ValueError('Camera hmirror must be a boolean')
            if spec.get('model') != 'ov5640':
                raise ValueError('The ov5640 driver requires the ov5640 camera model')
            if 'control' not in spec:
                if not simulation:
                    raise ValueError('A simulator fixture cannot select a production camera')
                continue
            address(spec['control'], spec['address'])
            if spec['address'] != 60 or len(spec['data']) != 8 or not 0 < spec['xclk_hz'] <= 24000000:
                raise ValueError('Invalid OV5640 DVP configuration')
            for name in ('xclk', 'pclk', 'vsync', 'href'):
                pin(spec[name], f'camera.{name}')
            for index, gpio in enumerate(spec['data']):
                pin(gpio, f'camera.d{index}')
            for name in ('power_down', 'select'):
                wire(spec[name], f'camera.{name}')

    if profile['id'] == 'waveshare-audio-v1.1':
        # Keep cap order independent of the order in the JSON array.
        for role, line in (('call_button', 9), ('button', 10), ('library_button', 11)):
            key = devices.get(role, {}).get('pin', {})
            if key.get('line') != line or key.get('active_low') is not True:
                raise ValueError('Expected K1 call, K2 camera, K3 library on EXIO9/10/11')


def resolve(profile, overrides=None):
    devices = device_map(profile)
    features = dict.fromkeys(FEATURES, False)
    features.update(dict.fromkeys(profile['extensions'], True))
    features.update(overrides or {})
    required = {
        'audio': ('microphone', 'speaker'), 'display': ('display',),
        'button': ('button' if 'button' in devices else 'library_button',), 'touch': ('touch',), 'rgb': ('rgb',), 'sd': ('sd',), 'camera': ('camera',),
    }
    for extension, dependencies in required.items():
        if features[extension] and not all(name in devices for name in dependencies):
            raise ValueError(f'{extension} requires configured devices: {", ".join(dependencies)}')
    if (features['wake'] or features['volume']) and not features['audio']:
        raise ValueError('Wake and volume require audio')
    if features['touch'] and (not features['display'] or devices['display']['driver'] != 'jd9853'):
        raise ValueError('Touch requires a JD9853 display with the current coordinate mapper')
    if features['camera'] and (not features['display'] or
                               devices['display']['driver'] != 'jd9853' or
                               profile['interaction'] != 'camera_companion'):
        raise ValueError('Camera requires the JD9853 viewfinder and camera_companion interaction')
    if features['audio']:
        mic, speaker = devices['microphone'], devices['speaker']
        if mic['pcm'] != speaker['pcm'] or mic['control'] != speaker['control']:
            raise ValueError('ES7210 and ES8311 must share the PCM and control buses')
    return features


def default_gain(profile):
    return -6 if profile['interaction'] == 'camera_companion' else -24


def generate(profile, features, directory):
    devices, buses = device_map(profile), profile['buses']
    selected = dict.fromkeys((name for name in ('display', 'button', 'touch', 'rgb', 'sd')
                              if features[name]))
    if features['button']:
        for key in ('library_button', 'call_button'):
            if key in devices:
                selected[key] = None
        if 'button' not in devices:
            selected.pop('button')
    if features['audio']:
        selected.update(dict.fromkeys(('microphone', 'speaker')))
    if features['camera'] or ('camera' in devices and 'control' not in devices['camera']):
        selected['camera'] = None
    wires = []
    for name in selected:
        device = devices[name]
        wires.extend(device[key] for key in ('pin', 'enable', 'reset', 'power_down', 'select') if key in device)
        wires.extend(panel['reset'] for panel in device.get('panels', []))
    using_expander = any('expander' in wire for wire in wires)
    if using_expander:
        selected['expander'] = None
    def driver(name):
        return devices[name]['driver'] if name in selected else None

    cmake = {name.upper(): 'ON' if enabled else 'OFF' for name, enabled in features.items()}
    cmake.update({
        'DEFAULT_GAIN_DB': default_gain(profile),
        'CAMERA_COMPANION': 'ON' if profile['interaction'] == 'camera_companion' else 'OFF',
        'DRIVER_TCA9555': 'ON' if using_expander else 'OFF',
        'VIEW_EYES': 'ON' if features['display'] and profile['display_view'] == 'eyes' else 'OFF',
        'VIEW_STATUS': 'ON' if features['display'] and profile['display_view'] == 'status' else 'OFF',
        'DRIVER_JD9853': 'ON' if driver('display') == 'jd9853' else 'OFF',
        'DRIVER_GC9A01': 'ON' if driver('display') == 'gc9a01' else 'OFF',
    })

    def values(spec, fields):
        return ', '.join(str(spec[field]) for field in fields.split())

    def bus(name, kind):
        spec = buses[name]
        return '{' + values(spec, 'port ' + ' '.join(BUS_FIELDS[kind])) + '}'

    def wire(spec):
        return '{' + f'{spec.get("gpio", -1)}, {spec.get("line", -1)}, ' + str(spec.get('active_low', False)).lower() + '}'

    lines = ['#pragma once', '#include "hardware_types.hpp"', 'namespace pikoo::hardware {',
             f'inline constexpr char Name[] = "{profile["id"]}";',
             f'inline constexpr char Interaction[] = "{profile["interaction"]}";',
             f'inline constexpr char DisplayView[] = "{profile["display_view"] if features["display"] else "none"}";']
    if using_expander:
        d = devices['expander']
        lines.append(f'inline constexpr I2c ExpanderBus{bus(d["bus"], "i2c")};')
        lines.append(f'inline constexpr int ExpanderAddress = {d["address"]};')
    if features['audio']:
        mic, spk = devices['microphone'], devices['speaker']
        lines += [
            f'inline constexpr I2c AudioControl{bus(mic["control"], "i2c")};',
            f'inline constexpr I2s AudioPcm{bus(mic["pcm"], "i2s")};',
            f'inline constexpr int MicAddress = {mic["address"]}, SpeakerAddress = {spk["address"]};',
            f'inline constexpr Wire SpeakerEnable{wire(spk["enable"])};',
        ]
    button = devices.get('button', {})
    lines.append(f'inline constexpr bool CameraButton = {str(button.get("role") == "camera").lower()};')
    if features['button']:
        for symbol, name in (('ButtonPin', 'button'), ('LibraryPin', 'library_button'), ('CallPin', 'call_button')):
            pin = wire(devices[name]['pin']) if name in devices else '{-1, -1, false}'
            lines.append(f'inline constexpr Wire {symbol}{pin};')
    if features['display']:
        d = devices['display']
        lines += [f'inline constexpr Spi DisplayBus{bus(d["bus"], "spi")};',
                  'inline constexpr Display Screen{' + values(d, 'dc clock_hz width height rotation') + '};',
                  'inline constexpr Panel Panels[]{']
        for p in d['panels']:
            lines.append('  {' + values(p, 'cs backlight') + ', ' + wire(p['reset']) + '},')
        lines.append('};')
    if features['touch']:
        d = devices['touch']
        lines += [f'inline constexpr I2c TouchBus{bus(d["bus"], "i2c")};',
                  f'inline constexpr int TouchAddress = {d["address"]};',
                  f'inline constexpr Wire TouchReset{wire(d["reset"])};']
    if features['rgb']:
        lines.append('inline constexpr LedRing Ring{' + values(devices['rgb'], 'gpio pixels') + '};')
    if features['sd']:
        lines.append('inline constexpr Sdmmc Sd{' + values(devices['sd'], 'clk cmd d0') + '};')
    if features['camera'] and 'control' in devices['camera']:
        d = devices['camera']
        data = ', '.join(map(str, d['data']))
        lines.append('inline constexpr Dvp Camera{' + bus(d['control'], 'i2c') + ', ' +
                     values(d, 'xclk pclk vsync href xclk_hz address') + ', {' + data + '}, ' +
                     wire(d['power_down']) + ', ' + wire(d['select']) + ', ' +
                     str(d.get('hmirror', False)).lower() + '};')
    lines.append('inline constexpr Driver Drivers[]{')
    for name in selected:
        chip = driver(name)
        model = devices[name]['model'] if name == 'camera' else chip
        lines.append(f'  {{"{name}", "{chip}", "{model}"}},')
    lines += ['  {nullptr, nullptr, nullptr},', '};',
              'inline constexpr const Driver *find_driver(std::string_view instance) {',
              '  for (const auto &driver : Drivers)',
              '    if (driver.instance && driver.instance == instance)',
              '      return &driver;',
              '  return nullptr;',
              '}']
    defaults = ', '.join(f'{{"{name}", {str(default).lower()}}}'
                         for name, default in profile['extensions'].items())
    if defaults:
        defaults += ', '
    lines += ['inline constexpr Default Defaults[]{' + defaults + '{nullptr, true}};',
              '} // namespace pikoo::hardware', '']
    write_generated(directory / 'hardware_profile.hpp', '\n'.join(lines))
    write_generated(directory / 'hardware_profile.cmake', ''.join(
        f'set(PIKOO_{name} {value})\n' for name, value in cmake.items()))


def write_generated(path, value):
    if not path.is_file() or path.read_text() != value:
        path.write_text(value)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--board', default=DEFAULT_BOARD)
    parser.add_argument('--profiles', type=Path, default=PROFILES)
    parser.add_argument('--simulate', action='store_true')
    parser.add_argument('--setting', action='append', default=[])
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    try:
        profile = load_profile(args.board, args.profiles, simulation=args.simulate)
        overrides = {}
        for flag in args.setting:
            name, value = flag.split('=', 1)
            if name.lower() not in FEATURES or value not in ('ON', 'OFF'):
                raise ValueError(f'Invalid feature setting {flag}')
            overrides[name.lower()] = value == 'ON'
        features = resolve(profile, overrides)
        if args.output:
            args.output.mkdir(parents=True, exist_ok=True)
            generate(profile, features, args.output)
        else:
            print(profile['build_name'], profile.get('default_wake_model', '-'),
                  *('ON' if features[name] else 'OFF' for name in FEATURES))
    except (KeyError, TypeError, ValueError) as error:
        parser.error(str(error))


if __name__ == '__main__':
    main()
