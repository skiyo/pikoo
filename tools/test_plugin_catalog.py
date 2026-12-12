# SPDX-License-Identifier: Apache-2.0
import json
from pathlib import Path
import tempfile
import unittest

from hardware_profiles import FEATURES, ROOT, board_ids, default_gain, load_profile
from plugin_catalog import discover, generate


class PluginCatalogTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)

    def add(self, name, **overrides):
        folder = self.root / name
        folder.mkdir(exist_ok=True)
        info = dict(id=name, version=1, description='Example', actions=['status'],
                    dependencies=[], permission='read', tools=[])
        info.update(overrides)
        (folder / 'plugin.json').write_text(json.dumps(info))
        (folder / 'plugin.hpp').touch()
        (folder / 'SKILL.md').write_text('# Example\n')
        return folder

    def test_all_firmware_modules_have_skills_and_unique_tool_owners(self):
        modules = discover([ROOT / 'firmware/core', ROOT / 'firmware/plugins'], -6)
        self.assertTrue(set(FEATURES).issubset(modules))
        self.assertEqual(sum(len(info['tools']) for _, info, _ in modules.values()), 20)
        for folder in (ROOT / 'firmware/plugins').iterdir():
            if folder.is_dir() and not folder.name.startswith('.'):
                self.assertIn(folder, [src for src, _, _ in modules.values()])

    def test_board_defaults_and_isolated_samples(self):
        for board in board_ids():
            profile = load_profile(board)
            generate(profile, self.root)
            header = (self.root / 'pikoo_catalog.hpp').read_text()
            self.assertIn(f'mode gain_db with value {default_gain(profile)}.', header)
            self.assertNotIn('@PIKOO_', header)
            self.assertNotIn('# Example', header)
            self.assertIn('install_device', header)
            generate(profile, self.root, examples=True)
            sample = (self.root / 'pikoo_catalog.hpp').read_text()
            self.assertIn('# Example viewfinder', sample)
            self.assertIn('# Example speaker', sample)
            self.assertNotIn('install_device', sample)

    def test_missing_empty_oversize_and_unexpanded_skills(self):
        skill = self.add('one') / 'SKILL.md'
        for text in ('  ', '\0', '字' * 342, '@MISSING@'):
            skill.write_text(text)
            with self.assertRaises(ValueError):
                discover([self.root], -6)
        skill.unlink()
        with self.assertRaises(FileNotFoundError):
            discover([self.root], -6)

    def test_active_tool_requires_an_implementation_and_valid_manifest(self):
        folder = self.add('one', tools=['sample'])
        (folder / 'plugin.hpp').unlink()
        with self.assertRaises(ValueError):
            discover([self.root], -6)
        for invalid in (dict(version=0), dict(id='A B'), dict(actions=['a', 'a']),
                        dict(tools=['bad name']), dict(missing='value')):
            self.add('one', **invalid)
            with self.assertRaises(ValueError):
                discover([self.root], -6)

    def test_duplicate_id_or_tool_owner_is_rejected(self):
        self.add('one', tools=['sample'])
        for conflict in (dict(id='one'), dict(tools=['sample'])):
            self.add('two', **conflict)
            with self.assertRaises(ValueError):
                discover([self.root], -6)

    def test_normalized_cpp_symbols_cannot_collide(self):
        self.add('one-two')
        self.add('one_two')
        with self.assertRaises(ValueError):
            discover([self.root], -6)

    def test_dependencies_resolve_before_children_and_reject_cycles(self):
        self.add('child', dependencies=['parent'])
        with self.assertRaises(ValueError):
            discover([self.root], -6)
        self.add('parent')
        self.assertEqual(list(discover([self.root], -6)), ['parent', 'child'])
        self.add('parent', dependencies=['child'])
        with self.assertRaises(ValueError):
            discover([self.root], -6)


if __name__ == '__main__':
    unittest.main()
