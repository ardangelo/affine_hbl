import unittest

from tools import audio_budget as budget
from tools.check_gba_link import IWRAM_LIMIT, check_reserve, iwram_peak


class AudioBudgetTests(unittest.TestCase):
    def test_peak_includes_alignment_and_only_one_overlay(self):
        sizes = {".iwram0": 13632, ".iwram1": 13676, ".iwram2": 12976}
        starts = {name: 0x03000000 + 13604 for name in sizes}
        peak = iwram_peak(13424 + max(sizes.values()), sizes, starts)
        self.assertEqual(peak, 27280)
        self.assertEqual(IWRAM_LIMIT - peak - budget.IWRAM_BYTES, 240)
        self.assertEqual(iwram_peak(1234, {}, {}), 1234)

    def test_memory_boundary(self):
        for name, reserve in (("IWRAM", budget.IWRAM_BYTES), ("EWRAM", budget.EWRAM_BYTES)):
            errors = []
            check_reserve(errors, name, reserve, reserve)
            self.assertFalse(errors)
            check_reserve(errors, name, reserve-1, reserve)
            check_reserve(errors, name, reserve, -1)
            self.assertEqual(len(errors), 2)

    def test_two_refresh_preparation_limit(self):
        budget.check_preparation("combat", 557792)
        with self.assertRaisesRegex(ValueError, "combat.*3999"):
            budget.check_preparation("combat", 557793)
