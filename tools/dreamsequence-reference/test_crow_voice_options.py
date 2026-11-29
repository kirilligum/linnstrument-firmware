import os
import pathlib
import subprocess
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
FIXTURE = ROOT / 'tests/fixtures/dreamsequence/crow_voice_options.csv'


class CrowVoiceOptionsReferenceTest(unittest.TestCase):
    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS for the upstream check')
    def test_regeneration_matches_fixture(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'crow_voice_options']
        self.assertEqual(subprocess.run(command, capture_output=True, check=True).stdout, FIXTURE.read_bytes())
