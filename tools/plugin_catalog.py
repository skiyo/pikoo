# SPDX-License-Identifier: Apache-2.0
"""Generate the Agent catalog for ESP-IDF and host builds from trusted source files."""
import argparse
import json
from pathlib import Path
import re

from hardware_profiles import FEATURES, ROOT, default_gain, load_profile, write_generated

KEYS = {'id', 'description', 'version', 'actions', 'dependencies', 'permission', 'tools'}
IDENTIFIER = r'[a-z][a-z0-9_]{0,63}'


def quoted(value):
    return json.dumps(value, ensure_ascii=False, separators=(',', ':'))


def unique_object(entries):
    obj = dict(entries)
    if len(obj) != len(entries):
        raise ValueError('duplicate manifest key')
    return obj


def discover(roots, gain):
    modules = {}
    symbols = set()
    owners = {}
    for root in roots:
        candidates = {p.parent for name in ('plugin.json', 'SKILL.md', 'plugin.hpp')
                      for p in root.glob('*/' + name)}
        for folder in sorted(candidates):
            path = folder / 'plugin.json'
            if not re.fullmatch(r'[a-z][a-z0-9_-]*', folder.name):
                raise ValueError(f'Invalid plugin directory {folder}')
            data = json.loads(path.read_text(encoding='utf-8'), object_pairs_hook=unique_object)
            if not isinstance(data, dict) or set(data) != KEYS:
                raise ValueError(f'{path}: expected {sorted(KEYS)}')
            name = data['id']
            if not isinstance(name, str) or not re.fullmatch(r'[a-z][a-z0-9_-]{0,14}', name):
                raise ValueError(f'{path}: invalid plugin id')
            symbol = name.replace('-', '_')
            if symbol in symbols:
                raise ValueError(f'{path}: duplicate plugin id {name}')
            symbols.add(symbol)
            if type(data['version']) is not int or not 1 <= data['version'] <= 65535:
                raise ValueError(f'{path}: invalid version')
            for key in ('description', 'permission'):
                value = data[key]
                if not isinstance(value, str) or not value.strip() or '\0' in value:
                    raise ValueError(f'{path}: invalid {key}')
            for key in ('actions', 'dependencies', 'tools'):
                values = data[key]
                pattern = r'[a-z][a-z0-9_-]{0,14}' if key == 'dependencies' else IDENTIFIER
                if (not isinstance(values, list) or
                        any(not isinstance(v, str) or not re.fullmatch(pattern, v) for v in values)
                        or len(set(values)) != len(values)):
                    raise ValueError(f'{path}: invalid {key}')
            for tool in data['tools']:
                if tool in owners:
                    raise ValueError(f'{path}: {tool} already owned by {owners[tool]}')
                owners[tool] = name
            skill = (folder / 'SKILL.md').read_text(encoding='utf-8')
            skill = skill.replace('@PIKOO_DEFAULT_GAIN_DB@', str(gain))
            if (not skill.strip() or '\0' in skill or len(skill.encode()) > 1024 or
                    re.search(r'@[A-Z_][A-Z0-9_]*@', skill)):
                raise ValueError(f'{path}: invalid Skill or unresolved parameter')
            header = folder / 'plugin.hpp'
            if not header.is_file() and (name not in FEATURES or data['tools'] or
                                         data['actions'] != ['status'] or data['permission'] != 'read'):
                raise ValueError(f'{path}: active plugins require plugin.hpp')
            modules[name] = (folder, data, skill)
    if not modules or len(modules) > 32 or len(owners) > 32:
        raise ValueError('Invalid catalog size (1–32 capabilities, at most 32 tools)')
    ordered = {}

    def visit(name, ancestors):
        if name in ancestors or name not in modules:
            raise ValueError(f'Cycle or missing dependency: {" -> ".join(ancestors + [name])}')
        if name not in ordered:
            for dep in modules[name][1]['dependencies']:
                visit(dep, ancestors + [name])
            ordered[name] = modules[name]

    for name in modules:
        visit(name, [])
    return ordered


def generate(profile, output, *, examples=False):
    roots = [ROOT / 'examples/plugins'] if examples else [ROOT / 'firmware' / d for d in ('core', 'plugins')]
    gain = default_gain(profile)
    modules = discover(roots, gain)
    if not examples:
        missing = set(FEATURES) - modules.keys()
        if missing:
            raise ValueError(f'Hardware extensions missing a manifest: {sorted(missing)}')
    lines = ['#pragma once', '#include "pikoo_runtime.hpp"']
    calls = []
    for name, (folder, data, skill) in modules.items():
        entry = ''
        if (folder / 'plugin.hpp').is_file():
            entry = ', install_' + name.replace('-', '_')
            lines.append(f'#include "{folder.parent.name}/{folder.name}/plugin.hpp"')
        args = [name, data['description'], quoted(data['actions']), quoted(data['dependencies']),
                data['permission'], skill]
        literal = ', '.join(quoted(arg) for arg in args) + ', ' + str(data['version'])
        tools = ', '.join(quoted(t) for t in data['tools'])
        calls.append(f'  if (!r.install(PluginManifest{{{literal}}}, {{{tools}}}{entry})) return false;')
    lines += ['namespace pikoo::plugins {', 'inline bool install_catalog(PluginRuntime &r) {',
              *calls, '  return true;', '}', '} // namespace pikoo::plugins', '']
    output.mkdir(parents=True, exist_ok=True)
    write_generated(output / 'pikoo_catalog.hpp', '\n'.join(lines))
    # Host probes use the same board defaults, including compiled-but-disabled peripherals.
    lines = ['#pragma once', 'namespace pikoo::sim {',
             f'inline constexpr int Gain = {gain};',
             f'inline constexpr bool Eyes = {str(profile["display_view"] == "eyes").lower()};',
             'struct Extension { const char *id; bool compiled, enabled; };',
             'inline constexpr Extension Board[] = {']
    for name in FEATURES:
        ext = profile['extensions']
        lines.append(f'  {{"{name}", {quoted(name in ext)}, {quoted(ext.get(name, False))}}},')
    lines += ['};', '} // namespace pikoo::sim', '']
    write_generated(output / 'pikoo_sim_board.hpp', '\n'.join(lines))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--board', required=True)
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--examples', action='store_true', help='Build the isolated sample catalog only')
    args = parser.parse_args()
    try:
        generate(load_profile(args.board), args.output, examples=args.examples)
    except (OSError, ValueError) as exc:
        parser.error(str(exc))
