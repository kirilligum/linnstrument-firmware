import hashlib
import pathlib
import subprocess
import tempfile
import unittest
from unittest.mock import patch

from verify import verify


class VerifyReferenceTest(unittest.TestCase):
    def test_checks_revision_and_file_contents(self):
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            (root / 'reference.lua').write_bytes(b'reference')
            manifest = {
                'dreamsequence_revision': 'expected',
                'upstream_files': [{'path': 'reference.lua',
                    'sha256': hashlib.sha256(b'reference').hexdigest()}],
            }
            with patch('verify.subprocess.run', return_value=subprocess.CompletedProcess([], 0, 'expected\n', '')):
                self.assertEqual(verify(root, manifest), [])
                (root / 'reference.lua').write_bytes(b'changed')
                self.assertEqual(verify(root, manifest), ['reference file changed: reference.lua'])
                (root / 'reference.lua').unlink()
                self.assertEqual(verify(root, manifest), ['missing reference file: reference.lua'])
            with patch('verify.subprocess.run', return_value=subprocess.CompletedProcess([], 0, 'other\n', '')):
                self.assertIn('checkout revision does not match manifest', verify(root, manifest))


if __name__ == '__main__':
    unittest.main()
