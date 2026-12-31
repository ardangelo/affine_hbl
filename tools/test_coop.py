"""Co-op traces must compare all gameplay columns in every camera and probe run."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from tools.team import coop


class CoopTrace(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.folder = Path(tmp.name)
        self.header = coop.METRICS + [name for name, _ in coop.fields()]
        for mode in coop.MODES:
            (self.folder / mode).mkdir()
            self.write_trace(mode)
        self.expected = dict(release_samples=6, late=0, drops=0, peak_obj=1000,
                             peak_build_cycles=510000, samples_per_focus=2,
                             fields_compared=188, differences=0, defeated=6,
                             samples=dict(lynch=2, kane=2, switch=2, bench=2))
        self.summary = self.folder / "summary.json"
        self.summary.write_text(json.dumps(self.expected))

    def write_trace(self, mode, **changes):
        row = dict.fromkeys(self.header, 0)
        row.update(delta=2, peak=1000, view=int(mode == "kane"),
                   cycles=510000 if mode == "bench" else 0)
        lines = [" ".join(self.header), " ".join(map(str, row.values()))]
        row.update(index=1, lticks=1, kticks=1, **changes)
        lines.append(" ".join(map(str, row.values())))
        path = self.folder / mode / "trace.txt"
        path.write_text("\n".join(lines) + "\n")
        return path

    def test_gameplay_matches_despite_focus_and_timing(self):
        coop.check_summary(self.folder, self.expected)

    def test_same_width_wrong_fields(self):
        for mode in coop.MODES:
            for replacement in ("other", "active4", "view"):
                with self.subTest(mode=mode, replacement=replacement):
                    path = self.write_trace(mode)
                    path.write_text(path.read_text().replace("active5", replacement))
                    with self.assertRaisesRegex(AssertionError, "unexpected co-op fields"):
                        coop.check_summary(self.folder, self.expected)
                    self.write_trace(mode)

    def test_missing_or_extra_data(self):
        for suffix in ("", " 0 0"):
            path = self.write_trace("kane")
            path.write_text(path.read_text().rstrip().rsplit(" ", 1)[0] + suffix)
            with self.assertRaises(ValueError):
                coop.check_summary(self.folder, self.expected)

    def test_gameplay_difference(self):
        for mode, key in (("kane", "lbank"), ("switch", "klock"), ("bench", "lastZ5")):
            with self.subTest(mode=mode):
                self.write_trace(mode, **{key: 1})
                with self.assertRaisesRegex(AssertionError, key):
                    coop.check_summary(self.folder, self.expected)
                self.write_trace(mode)

    def test_stale_summary(self):
        for change in (dict(fields_compared=74), dict(samples_per_focus=1),
                       dict(samples=dict(self.expected["samples"], bench=1))):
            self.summary.write_text(json.dumps(dict(self.expected, **change)))
            with self.assertRaisesRegex(AssertionError, "summary does not match"):
                coop.check_summary(self.folder, self.expected)
