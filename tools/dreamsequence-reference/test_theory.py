import csv
import os
import pathlib
import subprocess
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
FIXTURE = ROOT / 'tests/fixtures/dreamsequence/theory-triads.csv'
CHORD_NAMES = ROOT / 'tests/fixtures/dreamsequence/chord_names.csv'
CUSTOM_CHORD_NAMES = ROOT / 'tests/fixtures/dreamsequence/chord_custom_names.csv'
CHORD_RECOGNITION = ROOT / 'tests/fixtures/dreamsequence/chord_recognition.csv'
CHORD_PRESETS = ROOT / 'tests/fixtures/dreamsequence/chord_presets.csv'


class TheoryReferenceTest(unittest.TestCase):
    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS to compare upstream output')
    def test_chord_presets_regenerate_from_pinned_source(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'chord_presets']
        self.assertEqual(subprocess.run(command, capture_output=True, check=True).stdout, CHORD_PRESETS.read_bytes())

    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS to compare upstream output')
    def test_chord_recognition_regenerates_from_pinned_source(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'chord_recognition']
        self.assertEqual(subprocess.run(command, capture_output=True, check=True).stdout, CHORD_RECOGNITION.read_bytes())

    def test_chord_names_cover_every_scale_key_and_degree(self):
        with CHORD_NAMES.open(newline='') as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual(len(rows), 9 * 12 * 7)
        self.assertEqual(len({(r['scale'], r['tonic'], r['degree']) for r in rows}), len(rows))
        self.assertEqual(rows[0]['name'], 'C')

    def test_custom_chord_tags_cover_the_pinned_order(self):
        with CUSTOM_CHORD_NAMES.open(newline='') as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual([int(row['tag']) for row in rows], list(range(2, 35)))
        self.assertEqual(rows[0]['name'], 'Major')
        self.assertEqual(rows[-1]['name'], 'Half Diminished 7')

    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS to compare upstream output')
    def test_chord_names_regenerate_from_pinned_source(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'chord_names']
        self.assertEqual(subprocess.run(command, capture_output=True, check=True).stdout, CHORD_NAMES.read_bytes())

    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS to compare upstream output')
    def test_custom_chord_names_regenerate_from_pinned_source(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'chord_custom_names']
        self.assertEqual(subprocess.run(command, capture_output=True, check=True).stdout, CUSTOM_CHORD_NAMES.read_bytes())

    def test_reference_fixture_has_expected_anchors(self):
        with FIXTURE.open(newline='') as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual(len(rows), 9 * 14)
        self.assertEqual(len({(r['scale'], r['degree']) for r in rows}), 9 * 14)
        major = rows[0]
        minor = rows[14]
        self.assertEqual([major[k] for k in ('scale', 'degree', 'interval1', 'interval2', 'interval3')],
                         ['Major', '1', '0', '4', '7'])
        self.assertEqual([minor[k] for k in ('scale', 'degree', 'interval1', 'interval2', 'interval3')],
                         ['Natural Minor', '1', '0', '3', '7'])

    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS to compare upstream output')
    def test_regeneration_matches_fixture(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS']]
        first = subprocess.run(command, capture_output=True, check=True).stdout
        second = subprocess.run(command, capture_output=True, check=True).stdout
        self.assertEqual(first, second)
        self.assertEqual(first, FIXTURE.read_bytes())


if __name__ == '__main__':
    unittest.main()
