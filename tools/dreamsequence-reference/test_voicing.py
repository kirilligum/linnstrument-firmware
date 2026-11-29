import csv
import os
import pathlib
import subprocess
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
FIXTURE = ROOT / 'tests/fixtures/dreamsequence/voicing.csv'


class VoicingReferenceTest(unittest.TestCase):
    def test_voicing_anchors(self):
        with FIXTURE.open(newline='') as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual(len(rows), 1440)
        lookup = {(r['scale'], r['degree'], r['custom'], r['range'],
                   r['max_notes'], r['inversion']): r for r in rows}
        self.assertEqual(len(lookup), len(rows))
        self.assertEqual(lookup['1', '1', '0', '0', '25', '0']['notes'], '0;4;7')
        self.assertEqual(lookup['1', '1', '0', '4', '3', '0']['notes'], '0;7;12')
        self.assertEqual(lookup['1', '1', '0', '64', '25', '0']['count'], '64')

    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS to compare upstream output')
    def test_regeneration_matches_fixture(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'voicing']
        first = subprocess.run(command, capture_output=True, check=True).stdout
        second = subprocess.run(command, capture_output=True, check=True).stdout
        self.assertEqual(first, second)
        self.assertEqual(first, FIXTURE.read_bytes())


if __name__ == '__main__':
    unittest.main()
