import os
import csv
import pathlib
import subprocess
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
FIXTURE = ROOT / 'tests/fixtures/dreamsequence/key_transport.csv'


class KeyTransportReferenceTest(unittest.TestCase):
    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS for the upstream check')
    def test_stopped_sprocket_reset_keeps_pending_division(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'sprocket_reset']
        result = subprocess.run(command, capture_output=True, check=True).stdout
        fixture = ROOT / 'tests/fixtures/dreamsequence/sprocket_reset.csv'
        self.assertEqual(result, fixture.read_bytes())
        self.assertEqual(result.splitlines()[1:], [b'chord,24,24,24,false', b'sixteenth,12,24,12,false'])

    def test_third_k2_does_not_send_another_stop(self):
        fixture = ROOT / 'tests/fixtures/dreamsequence/transport_start.csv'
        with fixture.open(newline='') as file:
            rows = list(csv.DictReader(file))
        before = next(row for row in rows if row['case'] == 'k2_thrice_while_starting'
                      and row['stage'] == 'before_sync')
        self.assertEqual(before['state'], 'stopped')
        self.assertEqual(before['actions'].split('+').count('midi_stop'), 2)
        self.assertEqual(before['stop'], 'true')
        self.assertEqual(before['start_method'], 'start')

    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS for the upstream check')
    def test_regeneration_matches_fixture(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'key_transport']
        self.assertEqual(subprocess.run(command, capture_output=True, check=True).stdout, FIXTURE.read_bytes())

    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS'),
                         'set DS_TEST_REFERENCE and DS_TEST_NORNS for the upstream check')
    def test_transport_start_regeneration_matches_fixture(self):
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'transport_start']
        fixture = ROOT / 'tests/fixtures/dreamsequence/transport_start.csv'
        self.assertEqual(subprocess.run(command, capture_output=True, check=True).stdout, fixture.read_bytes())
