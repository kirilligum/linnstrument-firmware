import csv
import os
import pathlib
import subprocess
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
FIXTURE = ROOT / 'tests/fixtures/dreamsequence/arranger_shift.csv'


class ArrangerShiftReferenceTest(unittest.TestCase):
    def test_fixture_has_full_boundaries(self):
        with FIXTURE.open(newline='') as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual(len(rows), 2048)
        lookup = {(int(row['position']), int(row['shift']), int(row['segment'])): int(row['source'])
                  for row in rows}
        self.assertEqual(len(lookup), 2048)
        self.assertEqual(lookup[64, 1, 64], 0)
        self.assertEqual(lookup[1, -64, 1], 0)
        self.assertEqual(lookup[32, -2, 30], 32)

    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS to compare upstream output')
    def test_regeneration_matches_fixture(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'arranger_shift']
        self.assertEqual(subprocess.run(command, capture_output=True, check=True).stdout, FIXTURE.read_bytes())


if __name__ == '__main__':
    unittest.main()
