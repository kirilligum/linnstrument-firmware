import csv
import os
import pathlib
import subprocess
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
FIXTURE = ROOT / 'tests/fixtures/dreamsequence/arranger_shrink.csv'


class ArrangerShrinkReferenceTest(unittest.TestCase):
    def test_stale_one_shot_cue_selects_no_pattern(self):
        with FIXTURE.open(newline='') as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual(len(rows), 4)
        self.assertEqual(rows[2]['selected'], 'nil')
        self.assertEqual(rows[2]['stopped'], 'false')
        self.assertEqual(rows[1]['stopped'], 'true')

    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS to compare upstream output')
    def test_regeneration_matches_fixture(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'],
                   '--kind', 'arranger_shrink']
        self.assertEqual(subprocess.run(command, capture_output=True, check=True).stdout,
                         FIXTURE.read_bytes())


if __name__ == '__main__':
    unittest.main()
