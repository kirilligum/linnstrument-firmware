import subprocess
import sys
import unittest
from pathlib import Path

from capacity_bound import assess_capacity, lower_bound, lower_bound_with_raw_projects


class CapacityBoundTest(unittest.TestCase):
    def test_exact_combinatorial_bound(self):
        self.assertEqual(lower_bound(), (1195521, 149441))
        self.assertEqual(lower_bound(2), (2391041, 298881))

    def test_requires_at_least_one_copy(self):
        with self.assertRaises(ValueError):
            lower_bound(0)

    def test_exact_53_bit_integer_family(self):
        self.assertEqual(lower_bound(1, 53), (1518081, 189761))
        self.assertEqual(lower_bound(2, 53), (3036161, 379521))

    def test_rejects_unsupported_increment_width(self):
        for width in (0, 54):
            with self.assertRaises(ValueError):
                lower_bound(1, width)

    def test_two_songs_and_raw_project_family(self):
        self.assertEqual(lower_bound_with_raw_projects(), (3831553, 478945))

    def test_project_size_cannot_be_negative(self):
        with self.assertRaises(ValueError):
            lower_bound_with_raw_projects(project_count=-1)

    def test_stock_illustrative_two_state_budget(self):
        _, required = lower_bound(2, 53)
        self.assertEqual(assess_capacity(required, 230400, 29576), (29576, 259976, 119545))
        self.assertEqual(assess_capacity(required, 230400, 29576, 4096, 4096),
                         (21384, 251784, 127737))

    def test_budget_rejects_negative_values_and_impossible_reserves(self):
        with self.assertRaises(ValueError):
            assess_capacity(1, -1, 1)
        with self.assertRaises(ValueError):
            assess_capacity(1, 1, 4096, 4096, 1)

    def test_zero_deficit_is_not_a_fit_claim(self):
        self.assertEqual(assess_capacity(100, 70, 50, 10, 10), (30, 100, 0))

    def test_cli_requires_both_budget_sources(self):
        script = Path(__file__).with_name('capacity_bound.py')
        result = subprocess.run([sys.executable, str(script), '--available-flash', '230400'],
                                capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('must be provided together', result.stderr)


if __name__ == '__main__':
    unittest.main()
