import csv
import io
import os
import pathlib
import subprocess
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]


class EventNumericReferenceTest(unittest.TestCase):
    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS to run the upstream numeric check')
    def test_populated_song_tables_round_trip(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'capacity_song_sample']
        result = subprocess.run(command, capture_output=True, check=True, text=True).stdout
        self.assertEqual(list(csv.DictReader(io.StringIO(result))),
                         [{'events': '15360', 'chords': '8064'}])

    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS to run the upstream numeric check')
    def test_float_serialization_can_lose_precision(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'event_numeric_float']
        result = subprocess.run(command, capture_output=True, check=True, text=True).stdout
        rows = list(csv.DictReader(io.StringIO(result)))
        self.assertEqual([row['type'] for row in rows], ['integer', 'float', 'float'])
        self.assertEqual([row['equal'] for row in rows], ['true', 'false', 'false'])
        self.assertEqual(rows[0]['input'], rows[0]['reloaded'])
        self.assertNotEqual(rows[1]['input'], rows[1]['reloaded'])
        self.assertNotEqual(rows[2]['input'], rows[2]['reloaded'])

    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS to run the upstream numeric check')
    def test_number_parameter_and_table_save_round_trip(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'event_numeric']
        result = subprocess.run(command, capture_output=True, check=True, text=True).stdout
        rows = list(csv.DictReader(io.StringIO(result)))
        expected = [-4503599627370496, -2147483649, -1, 0, 1, 2147483648, 4503599627370495]
        self.assertEqual([int(row['input']) for row in rows], expected)
        for row in rows:
            self.assertEqual(row['input'], row['stored'])
            self.assertEqual(row['input'], row['reloaded'])


if __name__ == '__main__':
    unittest.main()
