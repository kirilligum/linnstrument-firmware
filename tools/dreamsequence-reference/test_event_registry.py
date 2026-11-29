import os
import pathlib
import subprocess
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]


class EventRegistryReferenceTest(unittest.TestCase):
    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS to compare upstream output')
    def test_regenerated_fixtures(self):
        for kind in ('event_targets', 'event_groups', 'mask_presets', 'event_options', 'event_triggers', 'event_change_mode', 'event_pattern', 'event_random_options', 'event_shuffle', 'event_generators', 'event_number_targets', 'event_random_number_targets', 'event_swing', 'event_timing', 'event_transform_targets', 'arranger_cue'):
            command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                       os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', kind]
            first = subprocess.run(command, capture_output=True, check=True).stdout
            second = subprocess.run(command, capture_output=True, check=True).stdout
            self.assertEqual(first, second)
            self.assertEqual(first, (ROOT / 'tests/fixtures/dreamsequence' / (kind + '.csv')).read_bytes())
