"""The inventory Cosmetics tab: the shipped options table (files/data/global/excel/d2rloader/core-rules/cosmetics.txt),
the test-only many-option fixture, the local-only art, and the art tool's pure steps (tools/cosmetics_art.py)."""
import csv
import re
import subprocess
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import cosmetics_art  # noqa: E402

FIXTURE = Path(__file__).resolve().parent / "fixtures/cosmetics-many.txt"
COLUMNS = ["Category", "Command", "Choice", "Name", "Note", "Requirement", "Preview", "Effect", "Unit", "Attr"]


def table(path):
    with path.open(encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


class OptionsTable(unittest.TestCase):
    def test_shipped_rows_are_the_real_choices(self):
        text = cosmetics_art.TABLE.read_bytes()
        self.assertTrue(text.endswith(b"\n") and b"\r" not in text, "the loader's table needs LF lines")
        rows = table(cosmetics_art.TABLE)
        self.assertEqual(list(rows[0]), COLUMNS)
        bosses = dict(re.findall(r"\{(\d+), \d+, \"(\w+)\"\}", (ROOT / "plugin/common/cosmetic_aura.h").read_text()))
        aura = {r["Command"]: int(r["Choice"]) for r in rows if r["Category"] == "aura"}
        self.assertEqual(aura, {"default": 0, **{name: int(c) for c, name in bosses.items()}})
        portal = {r["Command"]: int(r["Choice"]) for r in rows if r["Category"] == "portal"}
        self.assertEqual(portal, {"default": 0, "angelic": 2})  # PortalChoice::Angelic
        for r in rows:
            self.assertTrue(r["Effect"].startswith("data/hd/vfx/particles/") and r["Preview"], r)
            self.assertLess(max(len(r[k]) for k in ("Category", "Command")), 16, r)
            self.assertLess(max(len(r["Name"]), len(r["Preview"])), 40, r)
            self.assertLess(max(len(r["Note"]), len(r["Requirement"])), 64, r)
            self.assertTrue(all(32 <= ord(ch) < 127 for v in r.values() for ch in v), r)

    def test_fixture_is_test_only_and_long(self):
        shipped = {(r["Category"], r["Command"]) for r in table(cosmetics_art.TABLE)}
        rows = table(FIXTURE)
        self.assertEqual(list(rows[0]), COLUMNS)
        aura = [r for r in rows if r["Category"] == "aura"]
        self.assertGreaterEqual(len(aura), 12)
        self.assertLessEqual(len(aura), 24, "the layout's picker pool")
        for r in rows:
            if (r["Category"], r["Command"]) not in shipped:
                self.assertGreaterEqual(int(r["Choice"]), 900, "a fixture row must never be a choice the store allows")
        self.assertGreater(next(i for i, r in enumerate(aura) if r["Command"] == "rathma"), 5, "a real option past row 1")
        self.assertFalse((ROOT / "files/data").joinpath(*FIXTURE.parts[-2:]).exists())


class GeneratedArt(unittest.TestCase):
    def test_derived_art_is_gitignored(self):
        # derived from Blizzard art: rendered for the release package, never committed
        names = [f"files/data/{cosmetics_art.PANEL}/cosmetics_{n}.sprite" for n in ("backdrop", "tab", "preview_aura_rathma")]
        out = subprocess.run(["git", "check-ignore", *names], cwd=ROOT, capture_output=True, text=True).stdout.split()
        self.assertEqual(sorted(out), sorted(names))

    def test_the_release_renders_it(self):
        self.assertIn("tools/cosmetics_art.py", (ROOT / ".github/workflows/release.yml").read_text(encoding="utf-8"))


class Art(unittest.TestCase):
    def test_inset_frame_keeps_the_border_and_opens_the_centre(self):
        panel = np.full((300, 200, 4), 255.0)
        panel[10:-10, 10:-10, :3] = 5  # a light border round a dark inside
        frame = cosmetics_art.inset_frame(panel, (500, 400), c=30)
        self.assertEqual(frame.shape, (400, 500, 4))
        inside = cosmetics_art.opening(frame)
        self.assertTrue(inside[200, 250] and inside[11, 11] and not inside[5, 5] and not inside[395, 495])

    def test_whole_effect_fits_the_slot_and_locked_is_grey(self):
        effect = np.zeros((800, 700, 3))
        effect[200:300, 100:600] = [200, 40, 40]  # wider than the slot's shape: shrunk to fit, not cropped
        out = cosmetics_art.frame_effect(effect)
        self.assertEqual(out.shape, (296, 210, 4))
        ys, xs = np.nonzero(out[..., 0] > 100)
        self.assertAlmostEqual((xs.max() - xs.min() + 1) / 210, 0.88, delta=0.02)
        self.assertTrue(xs.min() > 8 and xs.max() < 202)
        grey = cosmetics_art.locked(out)
        self.assertTrue(np.allclose(grey[..., 0], grey[..., 2]))
        self.assertGreater(grey[..., 0].max() - grey[..., 0].min(), 150)


class Loop(unittest.TestCase):
    def test_loop_ends_where_it_starts(self):
        frames = [np.full((2, 2, 3), float(i)) for i in range(60)]
        out = cosmetics_art.loop(frames, 48, 12)
        self.assertEqual(len(out), 48)
        self.assertEqual(out[0][0, 0, 0], 48)    # frame 48 continues frame 47
        self.assertEqual(out[47][0, 0, 0], 47)
        self.assertEqual(out[12][0, 0, 0], 12)


if __name__ == "__main__":
    unittest.main()
