"""Guard the guest withdrawal dimensions against changes to the shipped tables."""
import csv
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import guest_item_grid as grid


class GuestGrid(unittest.TestCase):
    def test_grids(self):
        with (grid.EXCEL / "inventory.txt").open(encoding="latin1", newline="") as stream:
            rows = {r["class"]: (r["gridX"], r["gridY"]) for r in csv.DictReader(stream, delimiter="\t")}
        for name in ("Amazon", "Sorceress", "Necromancer", "Paladin", "Barbarian", "Druid", "Assassin", "Warlock"):
            for suffix in ("", "2"):
                self.assertEqual(rows[name + suffix], ("10", "8"))
        for name in ("Big Bank Page 1", "Big Bank Page2"):
            self.assertEqual(rows[name], ("10", "10"))
        for name in ("Transmogrify Box Page 1", "Transmogrify Box2"):
            self.assertEqual(rows[name], ("4", "4"))

    def test_known_footprints_and_exclusions(self):
        bases = {code: (w, h, ordinary) for code, w, h, ordinary, _ in grid.bases()}
        self.assertEqual(bases["qui"], (2, 3, True))
        self.assertEqual(bases["cap"], (2, 2, True))
        self.assertEqual(bases["cm3"], (1, 3, True))
        self.assertEqual(bases["box"], (2, 2, False))
        for code in ("rin", "amu", "jew", "hax"):
            self.assertTrue(bases[code][2], code)
        for code in ("r01", "ubtm", "rid"):
            self.assertFalse(bases[code][2], code)

    def test_plain_stacks_move_whole(self):
        stacks = {code: (ordinary, stack) for code, _, _, ordinary, stack in grid.bases()}
        for code in ("r01s", "key", "jav", "ibk"):
            self.assertEqual(stacks[code], (True, True), code)
        self.assertEqual(stacks["r01"], (False, True))  # the Runes tab's own stackable
        self.assertEqual(stacks["rin"], (True, False))
