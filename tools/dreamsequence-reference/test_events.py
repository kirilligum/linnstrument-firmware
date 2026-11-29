import csv
import os
import pathlib
import subprocess
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
FIXTURE = ROOT / 'tests/fixtures/dreamsequence/events.csv'


class EventReferenceTest(unittest.TestCase):
    def test_limit_and_order_anchors(self):
        with FIXTURE.open(newline='') as stream:
            rows = list(csv.DictReader(stream))
        def trace(name):
            return [(int(r['phase']), int(r['value'])) for r in rows if r['scenario'] == name]
        self.assertEqual(trace('pre_then_post'), [(1, 5), (2, 8)])
        self.assertEqual(trace('clamp_below'), [(2, 2)])
        self.assertEqual(trace('clamp_at_end'), [(2, 5), (2, 5)])
        self.assertEqual(trace('wrap_up'), [(2, 1), (2, 2)])
        self.assertEqual(trace('wrap_down'), [(2, 4), (2, 3)])
        random_trace = [(r['target'], int(r['value'])) for r in rows
                        if r['scenario'] == 'probability_and_random']
        self.assertEqual(random_trace, [('rng_1_100', 1), ('rng_1_4', 3),
                                        ('test', 3), ('rng_1_100', 50), ('test', 7)])
        wander = [(r['target'], int(r['value'])) for r in rows if r['scenario'] == 'wander_negative']
        self.assertEqual(wander, [('rng_1_2', 1), ('test', 1)])

    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS to compare upstream output')
    def test_regeneration_matches_fixture(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'events']
        first = subprocess.run(command, capture_output=True, check=True).stdout
        second = subprocess.run(command, capture_output=True, check=True).stdout
        self.assertEqual(first, second)
        self.assertEqual(first, FIXTURE.read_bytes())


if __name__ == '__main__':
    unittest.main()
