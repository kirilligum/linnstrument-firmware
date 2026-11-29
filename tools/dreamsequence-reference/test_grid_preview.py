import csv
import os
import pathlib
import subprocess
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
FIXTURE = ROOT / 'tests/fixtures/dreamsequence/grid_preview.csv'
LIFETIME_FIXTURE = ROOT / 'tests/fixtures/dreamsequence/grid_preview_lifetime.csv'


class GridPreviewReferenceTest(unittest.TestCase):
    def test_grid_preview_requires_enabled_preference_and_idle_transport(self):
        with FIXTURE.open(newline='') as file:
            rows = list(csv.DictReader(file))
        self.assertEqual(len(rows), 6)
        for row in rows:
            active = row['preview'] == '2' and row['transport'] in ('stopped', 'paused')
            self.assertEqual(row['chord'] == 'chord:5:6+play', active)
            self.assertEqual(row['sequence'] == 'note:29:0.80:24:3', active)
            if not active:
                self.assertEqual((row['chord'], row['sequence']), ('none', 'none'))

    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS for the upstream check')
    def test_regeneration_matches_pinned_upstream(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'grid_preview']
        self.assertEqual(subprocess.run(command, capture_output=True, check=True).stdout, FIXTURE.read_bytes())

    def test_preview_duration_advances_while_transport_is_stopped(self):
        with LIFETIME_FIXTURE.open(newline='') as file:
            rows = {row['stage']: row for row in csv.DictReader(file)}
        self.assertEqual(rows['preview']['events'], 'on:60:3')
        self.assertEqual(rows['stopped_pulses']['remaining'], '2')
        self.assertEqual(rows['first_running_pulse']['remaining'], '1')
        self.assertEqual(rows['paused_pulses']['events'], 'off:60:3')
        self.assertEqual(rows['paused_pulses']['lattice_enabled'], 'false')
        self.assertEqual(rows['second_running_pulse']['events'], 'none')

    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS for the upstream check')
    def test_lifetime_regeneration_matches_pinned_upstream(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'grid_preview_lifetime']
        self.assertEqual(subprocess.run(command, capture_output=True, check=True).stdout,
                         LIFETIME_FIXTURE.read_bytes())
