import csv
import os
import pathlib
import subprocess
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
FIXTURE = ROOT / 'tests/fixtures/dreamsequence/sequence.csv'


class SequenceReferenceTest(unittest.TestCase):
    def test_modes_and_boundaries(self):
        with FIXTURE.open(newline='') as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual(len(rows), 112)
        lookup = {(r['mask'], r['mode'], r['polyphony']): r for r in rows}
        self.assertEqual(len(lookup), 112)
        self.assertEqual(lookup['2185', '2', '2']['selected'], '1;4')
        self.assertEqual(lookup['2185', '3', '2']['selected'], '12;8')
        self.assertEqual(lookup['0', '4', '12']['selected'], '-')
        self.assertEqual(lookup['4095', '4', '1']['draws'].count(';'), 10)

    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS to compare upstream output')
    def test_regeneration_matches_fixture(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'sequence']
        first = subprocess.run(command, capture_output=True, check=True).stdout
        second = subprocess.run(command, capture_output=True, check=True).stdout
        self.assertEqual(first, second)
        self.assertEqual(first, FIXTURE.read_bytes())


if __name__ == '__main__':
    unittest.main()
