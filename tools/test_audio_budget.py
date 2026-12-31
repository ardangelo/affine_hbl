import unittest
from unittest.mock import patch

from tools import audio_budget as budget
from tools.audio import score
from tools.check_gba_link import IWRAM_LIMIT, check_reserve, iwram_peak


class AudioBudgetTests(unittest.TestCase):
    def test_caught_voices(self):
        events = score.arrange('caught')
        for t, *_ in score.chart('caught','vocals'):
            self.assertTrue(any(word >> 27 == 5 for word in events[t]), t)
        # One connected turn on the flute before the voice enters.
        turn = [word for t,row in events.items() if 21.56 <= t/score.FPS < 22.49
                for word in row if word >> 27 == 5]
        self.assertEqual(len(turn), 1)
        drums = [score.KIT[(word & 255)-1] for row in events.values()
                 for word in row if word >> 27 == 4]
        self.assertEqual(len(drums), 45)
        self.assertEqual(set(drums), {prefix+hit for prefix in ('','roll')
                                      for hit in ('head','edge','skin','tap')})
        self.assertLessEqual(max(map(len, events.values())), 3)

    def test_undertint(self):
        events = score.arrange('l01')
        self.assertEqual(events, score.arrange('l01'))
        times = sorted(events)
        self.assertEqual(times[0], 0)
        samples = score.ambient.SAMPLES
        self.assertLessEqual(sum(map(len,samples.values())),48*1024)
        hits = []
        for t,end in zip(times,times[1:]+[score.LENGTH['l01']]):
            self.assertGreaterEqual(end-t,2)
            word, = events[t]
            if word >> 27 == score.DRUM >> 27:
                hits.append([t,score.KIT[(word & 255)-1]])
            if word >> 27 == score.WAVE >> 27:
                self.assertLess((word & 255)+1, len(score.waves))
        self.assertEqual(hits,score.ambient.EVENTS)
        self.assertEqual(len(hits),1453)

    def test_score_end_delays(self):
        # The ambience cursor loops on the final delay. No other command
        # may advance it past the end or change the period.
        with patch.object(score, 'dictionary', {0: 0}):
            for song, period in score.LENGTH.items():
                stream = score.compile_song(song)
                self.assertEqual(stream[-1] & 2047, 0)
                self.assertGreater(stream[-1] >> 11, 0)
                self.assertEqual(sum(entry >> 11 for entry in stream), period)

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
