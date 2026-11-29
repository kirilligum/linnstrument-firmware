"""Optional integration test of the linked ARM note-aging routine."""
import importlib
import importlib.util
import os
import pathlib
import unittest


@unittest.skipUnless(importlib.util.find_spec('unicorn') and os.getenv('DS_TEST_ARM_ELF'),
                     'requires Unicorn and DS_TEST_ARM_ELF')
class ArmNoteProbeTest(unittest.TestCase):
    def test_actual_linked_function(self):
        probe = importlib.import_module('arm_note_probe')
        target, segments = probe.load_elf(pathlib.Path(os.environ['DS_TEST_ARM_ELF']))
        self.assertLessEqual(probe.measure(target, segments, 'packed', 0, 0), 16)
        for count in (1, 8, 128, 2048):
            for age in (0, 31, 32, 47, 48):
                stats = {}
                self.assertGreater(probe.measure(target, segments, 'packed', count, age, stats), 0)
                self.assertGreaterEqual(stats['stack_bytes'], 0)
                self.assertLess(stats['stack_bytes'], 4096)
