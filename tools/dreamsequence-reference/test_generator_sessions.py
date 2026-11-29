import csv
import os
import pathlib
import subprocess
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
FIXTURE = ROOT / 'tests/fixtures/dreamsequence/generator_sessions.csv'


class GeneratorSessionReferenceTest(unittest.TestCase):
    def test_fixture_scenarios(self):
        with FIXTURE.open(newline='') as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual(len(rows), 256)
        self.assertEqual({int(row['scope']) for row in rows}, {0, 1, 2, 3})
        self.assertEqual({int(row['clock']) for row in rows}, {1, 2})
        self.assertEqual({int(row['track']) for row in rows}, {1, 2})

    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS to compare upstream output')
    def test_regeneration_matches_fixture(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'generator_sessions']
        first = subprocess.run(command, capture_output=True, check=True).stdout
        second = subprocess.run(command, capture_output=True, check=True).stdout
        self.assertEqual(first, second)
        self.assertEqual(first, FIXTURE.read_bytes())


if __name__ == '__main__':
    unittest.main()
