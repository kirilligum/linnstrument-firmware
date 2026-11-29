import os
import pathlib
import unittest


class VirtualPulseArmProbeTest(unittest.TestCase):
    @unittest.skipUnless(os.getenv('DS_TEST_VIRTUAL_PULSE_ARM_ELF'),
                         'set DS_TEST_VIRTUAL_PULSE_ARM_ELF for the isolated ARM check')
    def test_low_edge_and_failure_paths(self):
        import arm_clock_queue_probe
        elf = pathlib.Path(os.environ['DS_TEST_VIRTUAL_PULSE_ARM_ELF'])
        for scenario in range(9):
            result = arm_clock_queue_probe.measure(elf, b'dsVirtualPulseArmProbe', scenario)
            self.assertEqual(result['value'], 1)
            self.assertLess(result['stack_bytes'], 4096)


if __name__ == '__main__':
    unittest.main()
