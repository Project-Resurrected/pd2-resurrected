"""Zhar's Grand Charms take a skill tab prefix (#3904): plugin/core-events/maps/zhar_charm.h's ids are the grand charm
skill tab rows of magicprefix.txt, one per class and tab, and both death drops use them."""
import re
import unittest
from pathlib import Path

import data_tables

MAPS = Path(__file__).resolve().parents[2] / "plugin/core-events/maps"


class ZharCharm(unittest.TestCase):
    def test_prefixes_are_the_grand_charm_skill_tabs(self):
        header = (MAPS / "zhar_charm.h").read_text("utf-8")
        ids = [int(n) for n in re.findall(r"\d+", re.search(r"SkillTabPrefixes\[\] = \{([^}]*)\}", header).group(1))]
        # the compile drops the `Expansion` divider; an affix id is the data row, from 0, plus 1
        rows = [r for r in data_tables.rows("magicprefix") if r["Name"] != "Expansion"]
        charms = {i + 1: r["mod1param"] for i, r in enumerate(rows)
                  if r["mod1code"] == "skilltab" and r["itype1"] == "lcha" and r["spawnable"] == "1"}
        self.assertEqual(sorted(ids), sorted(charms))
        self.assertEqual(sorted(int(charms[i]) for i in ids), list(range(24)))  # eight classes, three tabs each

    def test_zhar_and_his_mini_bosses_drop_it(self):
        deaths = (MAPS / "native_unique.cpp").read_text("utf-8")
        self.assertIn("ZharCharm(game, monster, seed, zhar_charm::ZharLevel);", deaths)
        self.assertIn("ZharCharm(game, monster, seed, zhar_charm::MiniBossLevel);", deaths)

    def test_a_missing_charm_entry_leaves_the_other_drops_on(self):
        # the keys part (every key, uber and map boss drop) is off when an entry of its row is missing
        uses = (MAPS.parent / "entry_uses.inc").read_text("utf-8").splitlines()
        keys = next(line for line in uses if line.startswith('PD2R_USES("part", "keys",'))
        self.assertNotRegex(keys, r"sig::(ItemSpawn|ItemDropSpot)\b")


if __name__ == "__main__":
    unittest.main()
