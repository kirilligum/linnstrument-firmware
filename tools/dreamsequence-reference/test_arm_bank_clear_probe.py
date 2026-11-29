import os
import pathlib
import unittest


class BankClearArmProbeTest(unittest.TestCase):
    @unittest.skipUnless(os.getenv('DS_TEST_PRODUCT_ARM_ELF'), 'requires a link-only diagnostic ELF')
    def test_isolated_stop_and_abort(self):
        import arm_clock_queue_probe
        elf = pathlib.Path(os.environ['DS_TEST_PRODUCT_ARM_ELF'])
        for scenario in (0, 1):
            result = arm_clock_queue_probe.measure(elf, b'dsBankClearArmProbe', scenario)
            self.assertLess(result['stack_bytes'], 1536)
