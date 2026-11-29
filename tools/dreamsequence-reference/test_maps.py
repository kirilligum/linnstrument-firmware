import csv
import os
import pathlib
import subprocess
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
FIXTURE = ROOT / 'tests/fixtures/dreamsequence/maps.csv'


class MapReferenceTest(unittest.TestCase):
    def test_all_maps_and_pitch_anchors(self):
        with FIXTURE.open(newline='') as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual(len(rows), 3 * 2 * 25 * 9 * 3)
        self.assertEqual({int(r['map']) for r in rows}, set(range(1, 26)))
        lookup = {(r['scale'], r['degree'], r['tonic'], r['custom'], r['map'],
                   r['note_index'], r['octave']): int(r['result']) for r in rows}
        self.assertEqual(len(lookup), len(rows))
        self.assertEqual(lookup['1', '1', '0', '0', '1', '1', '0'], 0)
        self.assertEqual(lookup['1', '1', '0', '0', '1', '2', '0'], 4)
        self.assertEqual(lookup['1', '1', '0', '0', '1', '0', '0'], -5)
        self.assertEqual(lookup['2', '4', '9', '0', '9', '25', '0'], 24)
        self.assertEqual(lookup['1', '1', '0', '1', '2', '2', '0'], 7)

    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS to compare upstream output')
    def test_regeneration_matches_fixture(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'maps']
        first = subprocess.run(command, capture_output=True, check=True).stdout
        second = subprocess.run(command, capture_output=True, check=True).stdout
        self.assertEqual(first, second)
        self.assertEqual(first, FIXTURE.read_bytes())


if __name__ == '__main__':
    unittest.main()
