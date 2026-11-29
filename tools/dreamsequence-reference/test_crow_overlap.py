import os
import pathlib
import subprocess
import sys
import tempfile
import unittest

from crow_source import verify_crow

ROOT = pathlib.Path(__file__).resolve().parents[2]
FIXTURE = ROOT / 'tests/fixtures/dreamsequence/crow_overlap.csv'



class CrowOverlapReferenceTest(unittest.TestCase):
    def test_missing_and_changed_reference_is_rejected(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = pathlib.Path(temporary)
            self.assertIn('missing Crow reference file: lua/output.lua', verify_crow(root))
            (root / 'lua').mkdir()
            (root / 'lua/output.lua').write_text('changed')
            self.assertIn('Crow reference file changed: lua/output.lua', verify_crow(root))

    @unittest.skipUnless(os.getenv('DS_TEST_REFERENCE') and os.getenv('DS_TEST_NORNS')
                         and os.getenv('DS_TEST_CROW_SOURCE'),
                         'set DS_TEST_REFERENCE, DS_TEST_NORNS and DS_TEST_CROW_SOURCE')
    def test_upstream_command_order(self):
        crow = pathlib.Path(os.environ['DS_TEST_CROW_SOURCE'])
        self.assertEqual(verify_crow(crow), [])
        command = [sys.executable, str(ROOT / 'tools/dreamsequence-reference/run_theory.py'),
                   os.environ['DS_TEST_REFERENCE'], os.environ['DS_TEST_NORNS'], '--kind', 'crow_overlap']
        self.assertEqual(subprocess.run(command, capture_output=True, check=True).stdout, FIXTURE.read_bytes())


if __name__ == '__main__':
    unittest.main()
