import csv
import os
import pathlib
import subprocess
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
FIXTURE = ROOT / 'tests/fixtures/dreamsequence/lattice.csv'
FULL_FIXTURE = ROOT / 'tests/fixtures/dreamsequence/lattice_full.csv'
PAUSE_FIXTURE = ROOT / 'tests/fixtures/dreamsequence/lattice_pause.csv'
PAUSE_ZERO_FIXTURE = ROOT / 'tests/fixtures/dreamsequence/lattice_pause_zero.csv'


class LatticeReferenceTest(unittest.TestCase):
    def test_event_order_and_swing_anchors(self):
        with FIXTURE.open(newline='') as stream:
            rows = list(csv.DictReader(stream))
        at_start = [r['callback'] for r in rows if r['scenario'] == 'straight' and r['pulse'] == '0']
        self.assertEqual(at_start, ['sixteenth', 'chord_pre', 'chord', 'sequence'])
        swung = [(int(r['pulse']), r['callback']) for r in rows
                 if r['scenario'] == 'swing' and r['callback'] in ('chord_pre', 'chord')]
        self.assertIn((48, 'chord_pre'), swung)
        self.assertIn((57, 'chord'), swung)
        changed = [int(r['pulse']) for r in rows
                   if r['scenario'] == 'division_change' and r['callback'] == 'chord']
        self.assertEqual(changed, [0, 48, 72, 96, 120, 144])

    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS to compare upstream output')
    def test_regeneration_matches_fixture(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'lattice']
        first = subprocess.run(command, capture_output=True, check=True).stdout
        second = subprocess.run(command, capture_output=True, check=True).stdout
        self.assertEqual(first, second)
        self.assertEqual(first, FIXTURE.read_bytes())

    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS to compare upstream output')
    def test_full_sprocket_regeneration_matches_fixture(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'lattice_full']
        self.assertEqual(subprocess.run(command, capture_output=True, check=True).stdout,
                         FULL_FIXTURE.read_bytes())

    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS to compare upstream output')
    def test_pause_regeneration_matches_fixture(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'lattice_pause']
        self.assertEqual(subprocess.run(command, capture_output=True, check=True).stdout,
                         PAUSE_FIXTURE.read_bytes())

    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS to compare upstream output')
    def test_pause_at_zero_regeneration_matches_fixture(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'lattice_pause_zero']
        self.assertEqual(subprocess.run(command, capture_output=True, check=True).stdout,
                         PAUSE_ZERO_FIXTURE.read_bytes())


if __name__ == '__main__':
    unittest.main()
