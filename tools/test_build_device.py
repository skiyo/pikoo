# SPDX-License-Identifier: Apache-2.0
"""Build request safety with a fake compiler; never opens USB or loads weights."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


class PrivateBuildSafety(unittest.TestCase):
    def run_build(self, directory, policy=True, version='ESP-IDF v5.5.5', artifact_version=True, board=None, extensions=()):
        root = Path(directory).resolve()
        fake = root/'idf.py'
        fake.write_text('#!' + sys.executable + '\nimport os,sys,json\n'
            'if "--version" in sys.argv:print(os.environ["FAKE_IDF_VERSION"])\n'
            'else:open(os.environ["FAKE_BUILD_REQUEST"],"w").write(json.dumps(sys.argv[1:]))\n')
        fake.chmod(0o700)
        model = root/'hi_pikoo.tflite'; model.write_bytes(b'fixture-only-not-a-model')
        if policy: (root/'wake-policy.json').write_text('{}')
        output = root/'private-build'
        env = {**os.environ, 'PATH': str(root) + os.pathsep + os.environ['PATH'],
            'IDF_PATH': str(root/'unused-idf'), 'FAKE_IDF_VERSION': version,
            'FAKE_BUILD_REQUEST': str(root/'request.json'), 'PIKOO_BUILD_DIR': str(output),
            'PIKOO_FIRMWARE_VERSION': 'custom-dev-fixture'}
        for name in ('PIKOO_WAKE_MODEL', 'PIKOO_WAKE_POLICY'):
            env.pop(name, None)
        if not artifact_version: env.pop('PIKOO_FIRMWARE_VERSION', None)
        build_args = ['--board', board, *extensions] if board else [str(model)]
        result = subprocess.run(['bash', str(Path(__file__).with_name('build-device.sh')), *build_args],
            env=env, capture_output=True, text=True, timeout=10)
        return result, root, output

    def test_private_build_uses_separate_config_and_never_flashes_a_device(self):
        with tempfile.TemporaryDirectory() as folder:
            result, root, output = self.run_build(folder)
            self.assertEqual(result.returncode, 0, result.stderr)
            args = json.loads((root/'request.json').read_text())
            self.assertEqual(args[args.index('-B')+1], str(output))
            self.assertIn('-DSDKCONFIG='+str(output/'sdkconfig'), args)
            self.assertIn('-DPIKOO_WAKE_POLICY='+str(root/'wake-policy.json'), args)
            self.assertIn('-DPROJECT_VER=custom-dev-fixture', args)
            self.assertIn('-DPIKOO_WAKE_BENCHMARK=OFF', args)
            self.assertEqual(args[-1], 'build')
            self.assertNotIn('flash', args)
            self.assertNotIn('--port', args)

    def test_hi_model_without_policy_is_rejected_before_new_build_directory(self):
        with tempfile.TemporaryDirectory() as folder:
            result, root, output = self.run_build(folder, policy=False)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('matching frozen wake-policy', result.stderr)
            self.assertFalse(output.exists())
            self.assertFalse((root/'request.json').exists())

    def test_wrong_toolchain_does_not_create_or_reconfigure_build(self):
        with tempfile.TemporaryDirectory() as folder:
            result, root, output = self.run_build(folder, version='ESP-IDF v5.4.2')
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('requires ESP-IDF 5.5.5', result.stderr)
            self.assertFalse(output.exists())
            self.assertFalse((root/'request.json').exists())

    def test_board_defaults_use_the_expected_wake_configuration(self):
        public_model_dir = Path(__file__).resolve().parents[1] / 'models/hi-pikoo'
        for board in ('esp32s3-core', 'waveshare-audio-v1.1', 'waveshare-dualeye-1.28'):
            with self.subTest(board=board), tempfile.TemporaryDirectory() as folder:
                result, root, _ = self.run_build(folder, policy=False, board=board)
                self.assertEqual(result.returncode, 0, result.stderr)
                args = json.loads((root/'request.json').read_text())
                self.assertIn('-DPIKOO_BOARD='+board, args)
                audio_board = board != 'esp32s3-core'
                enabled = 'ON' if audio_board else 'OFF'
                for flag in ('AUDIO', 'DISPLAY', 'WIFI', 'BUTTON', 'VOLUME', 'WAKE'):
                    self.assertIn(f'-DPIKOO_{flag}={enabled}', args)
                self.assertIn('-DPIKOO_SD=' + ('ON' if board == 'waveshare-audio-v1.1' else 'OFF'), args)
                model = public_model_dir / 'hi_pikoo.tflite' if audio_board else ''
                policy = public_model_dir / 'wake-policy.json' if audio_board else ''
                self.assertIn(f'-DPIKOO_WAKE_MODEL={model}', args)
                self.assertIn(f'-DPIKOO_WAKE_POLICY={policy}', args)
                self.assertFalse(any(arg.startswith('-DPIKOO_LIVE=') for arg in args))

    def test_live_video_is_default_and_round_board_only(self):
        for board, flags, expected in (
                ('waveshare-audio-v1.1', (), 'ON'),
                ('waveshare-audio-v1.1', ('--no-camera',), 'OFF'),
                ('waveshare-audio-v1.1', ('--no-display',), 'OFF'),
                ('waveshare-audio-v1.1', ('--no-touch', '--no-sd'), 'ON'),
                ('waveshare-audio-v1.1', ('--live-video',), 'ON'),
                ('waveshare-audio-v1.1', ('--live-video', '--no-camera'), None),
                ('waveshare-audio-v1.1', ('--no-button', '--live-video'), None),
                ('waveshare-dualeye-1.28', ('--live-video',), None),
                ('esp32s3-core', ('--live-video',), None)):
            with self.subTest(board=board, flags=flags), tempfile.TemporaryDirectory() as folder:
                result, root, _ = self.run_build(folder, board=board, extensions=flags)
                request = root / 'request.json'
                if expected is None:
                    self.assertNotEqual(result.returncode, 0)
                    self.assertFalse(request.exists())
                else:
                    self.assertEqual(result.returncode, 0, result.stderr)
                    self.assertIn('-DPIKOO_LIVE_VIDEO=' + expected, json.loads(request.read_text()))

    def test_benchmark_selection_requires_a_display_and_dualeye_wake(self):
        for board in ('waveshare-dualeye-1.28','waveshare-audio-v1.1','esp32s3-core'):
            with tempfile.TemporaryDirectory() as folder:
                result, root, _ = self.run_build(folder, board=board, extensions=('--wake-benchmark',))
                if board == 'waveshare-dualeye-1.28':
                    self.assertEqual(result.returncode, 0, result.stderr)
                    self.assertIn('-DPIKOO_WAKE_BENCHMARK=ON', json.loads((root/'request.json').read_text()))
                else:
                    self.assertNotEqual(result.returncode, 0)

    def test_audio_board_can_explicitly_omit_wake(self):
        with tempfile.TemporaryDirectory() as folder:
            result, root, _ = self.run_build(folder, board='waveshare-audio-v1.1',
                                             extensions=('--no-wake',))
            self.assertEqual(result.returncode, 0, result.stderr)
            args = json.loads((root/'request.json').read_text())
            self.assertIn('-DPIKOO_AUDIO=ON', args)
            self.assertIn('-DPIKOO_WAKE=OFF', args)
            self.assertIn('-DPIKOO_WAKE_MODEL=', args)
            self.assertIn('-DPIKOO_WAKE_POLICY=', args)

    def test_wifi_and_volume_select_independently_of_audio(self):
        profiles = (
            ('esp32s3-core', ('--wifi',), 'ON', 'OFF', 'OFF', 'OFF'),
            ('waveshare-audio-v1.1', ('--no-wifi', '--no-volume', '--no-button'),
             'OFF', 'ON', 'OFF', 'OFF'),
        )
        for board, flags, wifi, audio, button, volume in profiles:
            with self.subTest(board=board), tempfile.TemporaryDirectory() as folder:
                result, root, _ = self.run_build(folder, board=board, extensions=flags)
                self.assertEqual(result.returncode, 0, result.stderr)
                args = json.loads((root/'request.json').read_text())
                for name, value in (('WIFI', wifi), ('AUDIO', audio),
                                    ('BUTTON', button), ('VOLUME', volume)):
                    self.assertIn('-DPIKOO_'+name+'='+value, args)

    def test_default_version_keeps_bash32_compatible_build_command(self):
        with tempfile.TemporaryDirectory() as folder:
            result, root, _ = self.run_build(folder, artifact_version=False)
            self.assertEqual(result.returncode, 0, result.stderr)
            args = json.loads((root/'request.json').read_text())
            self.assertIn('-DPROJECT_VER=' + (Path(__file__).resolve().parents[1]/'VERSION').read_text().strip(), args)


if __name__ == '__main__': unittest.main()
