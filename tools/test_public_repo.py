# Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
import importlib.util,json,unittest
from pathlib import Path
spec=importlib.util.spec_from_file_location('public_check',Path(__file__).with_name('check-public-repo.py'))
module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
class PublicArtifacts(unittest.TestCase):
 def test_secrets_are_reported_without_echoing_values(self):
  key='sk-proj-'+'sensitive'*8
  issues=module.check_file('src/example.py',('key="'+key+'"').encode())
  self.assertTrue(issues);self.assertNotIn(key,json.dumps(issues))
  short='sk-'+'a1'*16
  issues=module.check_file('example.md',short.encode())
  self.assertTrue(issues);self.assertNotIn(short,json.dumps(issues))
 def test_private_artifacts_are_blocked_but_approved_weights_are_allowed(self):
  for name in ['.env.local','profiles/AGENT.md','device.nvs.bin','factory-full.bin','family.wav','family.pikoo3','family.pikoo4','private/profile.json','training/candidate.weights.h5','models/other.tflite']:
   self.assertTrue(module.check_file(name,b'fixture'),name)
  for header in (b'PIKOO3-SHA256 ', b'PIKOO4-SHA256 ', b'PIKOO3\n', b'PIKOO4\n'):
   self.assertTrue(module.check_file('renamed.txt', header + b'fixture'))
  for name in module.REVIEWED_WEIGHTS:self.assertFalse(module.check_file(name,b'fixture'))
 def test_examples_require_placeholders(self):
  self.assertFalse(module.check_file('examples/config.json',b'{"api_key":"YOUR_API_KEY","network":{}}'))
  self.assertTrue(module.check_file('examples/config.json',b'{"api_key":"a-private-value"}'))

 def test_no_private_or_retired_files(self):
  for name in ['archive.zip','docs/verification.json','docs/releases/report.md','backups/data.json',
               'firmware/pikoo.bin','training/voice.npz','models/other/config.json']:
   self.assertTrue(module.check_file(name,b'fixture'),name)
  self.assertTrue(module.check_file('firmware/core/api.cpp',b'family_memory'))

class PluginPublication(unittest.TestCase):
    def test_untracked_skill_and_sample_implementation_block_publication(self):
        root = Path(__file__).resolve().parents[1]
        files = {str(f.relative_to(root)) for base in ('firmware/core', 'firmware/plugins', 'examples/plugins')
                 for f in (root / base).glob('*/*') if f.is_file()}
        self.assertFalse(module.check_plugins(root, files))
        missing = {'firmware/core/device/SKILL.md', 'examples/plugins/volume/plugin.hpp'}
        self.assertEqual({i['file'] for i in module.check_plugins(root, files - missing)}, missing)


class FirmwareIdentity(unittest.TestCase):
    def test_both_voice_images_require_exact_detector_policy_and_skill(self):
        from hashlib import sha256
        from wake_distribution import check_image, BUILTIN_DIR, CORE

        model = (BUILTIN_DIR / 'hi_pikoo.tflite').read_bytes()
        digest = sha256((BUILTIN_DIR / 'wake-policy.json').read_bytes()).hexdigest()
        base = model + (sha256(model).hexdigest() + '\0' + digest + '\0').encode()
        extensions = ['wake','audio','volume']
        for board, db in [('waveshare-dualeye-1.28', -24), ('waveshare-audio-v1.1', -6)]:
            skill = f'mode gain_db with value {db}.'.encode()
            result = check_image(board, extensions, base + skill)
            self.assertEqual(result['default_gain_db'], db)
            for invalid in (base, base[1:] + skill, base[:-2] + skill, model + base + skill):
                with self.assertRaises(ValueError):
                    check_image(board, extensions, invalid)
        with self.assertRaises(ValueError):
            check_image(CORE, [], base)
        with self.assertRaises(ValueError):
            check_image(CORE, extensions, b'core')
        self.assertEqual(check_image(CORE, [], b'core'), {})

    def test_packager_refuses_voice_boards_before_opening_build(self):
        spec = importlib.util.spec_from_file_location('pack', Path(__file__).with_name('package-target.py'))
        pack = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(pack)
        for board in ('waveshare-audio-v1.1', 'waveshare-dualeye-1.28'):
            with self.assertRaisesRegex(ValueError, 'model-free'):
                pack.package(None, board, None)

    def test_component_notices_include_nested_libraries_and_skip_empty_entry(self):
        import tempfile
        spec = importlib.util.spec_from_file_location('pack', Path(__file__).with_name('package-target.py'))
        pack = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(pack)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            (root / 'LICENSE').write_bytes(b'sdk')
            lib = root / 'json' / 'cJSON'
            lib.mkdir(parents=True)
            (lib / 'LICENSE.txt').write_bytes(b'library')
            (lib / 'private').write_bytes(b'excluded')
            (lib / 'tests').mkdir()
            (lib / 'tests' / 'LICENSE').write_bytes(b'unit test framework')
            meta = dict(idf_path=str(root), build_components=['json', ''],
                        build_component_paths=[str(lib.parent), ''])
            self.assertEqual(pack.component_licenses(meta), {
                'licenses/esp-idf/LICENSE': b'sdk',
                'licenses/json/cJSON/LICENSE.txt': b'library',
            })
            meta['build_components'][-1] = 'other'
            with self.assertRaises(ValueError):
                pack.component_licenses(meta)

    def test_video_verifier_requires_an_explicit_opt_out_for_trimmed_audio(self):
        from wake_distribution import parse_args

        args = ['--board', 'waveshare-audio-v1.1', '--build', 'build-audio']
        self.assertIsNone(parse_args(args).live_video)
        self.assertIs(parse_args(args + ['--live-video']).live_video, True)
        self.assertIs(parse_args(args + ['--no-live-video']).live_video, False)

    def test_live_video_build_requires_matching_profile_and_board(self):
        from wake_distribution import check_profile

        board = 'waveshare-audio-v1.1'
        video = b'rtc_sharing\0video link\0'
        check_profile(board, b'standard', False)
        check_profile(board, video, True)
        for target, image, enabled in [(board, video, False), (board, b'', True),
                                       (board, b'rtc_sharing\0', True),
                                       ('esp32s3-core', video, True)]:
            with self.assertRaises(ValueError):
                check_profile(target, image, enabled)

    def test_default_build_requires_exact_board_dependencies(self):
        from wake_distribution import check_dependencies

        component = {'version': '1.0', 'component_hash': 'a'}
        expected = {'target': 'esp32s3', 'dependencies': {'driver': component}}
        self.assertEqual(check_dependencies(expected, expected), 1)
        for deps in ({}, {'extra': component, 'driver': component},
                     {'driver': dict(component, version='2.0')},
                     {'driver': dict(component, component_hash='b')}):
            with self.assertRaisesRegex(ValueError, 'dependency mismatch'):
                check_dependencies(expected, dict(expected, dependencies=deps))
        with self.assertRaisesRegex(ValueError, 'target'):
            check_dependencies(expected, dict(expected, target='other'))
