# SPDX-License-Identifier: Apache-2.0
import copy
import unittest

from hardware_profiles import PROFILES, board_ids, load_profile, resolve, validate


class HardwareProfilesTest(unittest.TestCase):
    def setUp(self):
        self.audio = load_profile('waveshare-audio-v1.1')

    def test_all_shipped_profiles_resolve(self):
        for name in board_ids():
            with self.subTest(name=name):
                profile = load_profile(name)
                resolve(profile)
        self.assertEqual({k['id']: k['pin']['line'] for k in self.audio['devices']['buttons']},
                         {'call': 9, 'camera': 10, 'library': 11})
        self.assertTrue(resolve(self.audio)['wake'])
        self.assertFalse(self.audio['extensions']['wake'])
        self.assertTrue(resolve(self.audio)['sd'])
        self.assertFalse(self.audio['extensions']['sd'])
        self.assertFalse(resolve(load_profile('esp32s3-core'))['wifi'])
        self.assertTrue(resolve(load_profile('esp32s3-core'), {'wifi': True})['wifi'])

    def test_cap_order_cannot_be_reversed(self):
        keys = self.audio['devices']['buttons']
        keys[1]['pin'], keys[2]['pin'] = keys[2]['pin'], keys[1]['pin']
        with self.assertRaisesRegex(ValueError, 'K1 call'):
            validate(self.audio)

    def test_camera_orientation_is_an_explicit_board_choice(self):
        camera = self.audio['devices']['camera']
        self.assertIs(camera['hmirror'], True)
        for value in (0, 1, 'false', None):
            camera['hmirror'] = value
            with self.assertRaisesRegex(ValueError, 'hmirror'):
                validate(self.audio)
        del camera['hmirror']
        validate(self.audio)

    def test_rejects_unknown_chip_and_conflicting_wiring(self):
        mutations = (
            ('Duplicate button', lambda p: p['devices']['buttons'][1].update(id='library')),
            ('Invalid button id', lambda p: p['devices']['buttons'][1].update(id='agent')),
            ('Expander line 10 conflict', lambda p: p['devices']['buttons'][1]['pin'].update(line=10)),
            ('Invalid button role', lambda p: p['devices']['buttons'][1].update(driver='gpio')),
            ('unknown driver', lambda p: p['devices']['rgb'].update(driver='fantasy-chip')),
            ('unknown driver', lambda p: p['devices']['camera'].update(driver='ov5642')),
            ('requires the ov5640 camera model', lambda p: p['devices']['camera'].update(model='ov5642')),
            ('GPIO 38 conflict', lambda p: p['devices']['display']['panels'][0].update(cs=38)),
            ('Expander line 0 conflict', lambda p: p['devices']['touch']['reset'].update(line=0)),
            ('conflicting I2C address', lambda p: p['devices']['touch'].update(address=32)),
        )
        for error, mutate in mutations:
            with self.subTest(error=error):
                profile = copy.deepcopy(self.audio)
                mutate(profile)
                with self.assertRaisesRegex(ValueError, '(?i)' + error):
                    validate(profile)

    def test_rejects_missing_driver_dependency_and_unsafe_profile_id(self):
        for flags, error in (({'audio': False}, 'require audio'),
                             ({'display': False}, 'requires a JD9853')):
            with self.subTest(flags=flags), self.assertRaisesRegex(ValueError, error):
                resolve(self.audio, flags)
        del self.audio['devices']['microphone']
        with self.assertRaisesRegex(ValueError, 'audio requires configured devices'):
            resolve(self.audio)
        with self.assertRaisesRegex(ValueError, 'Invalid hardware profile ID'):
            load_profile('../esp32s3-core')

    def test_camera_fixture_cannot_enter_a_production_build(self):
        fixtures = PROFILES.parent / 'simulator' / 'profiles'
        fixture = load_profile('simulator-gpio-camera', fixtures, simulation=True)
        self.assertEqual(fixture['devices']['camera']['model'], 'ov5640')
        with self.assertRaisesRegex(ValueError, 'simulator fixture'):
            load_profile('simulator-gpio-camera', fixtures)
