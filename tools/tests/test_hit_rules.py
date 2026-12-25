"""Hit rules (#3610): physical pierce is granted as the stat D2R's hits read, and the to-hit cells the host check pins."""
import re
import unittest

import data_tables as d

OLD, NEW = "passive_phys_pierce", "passive_dmg_pierce"


class HitRules(unittest.TestCase):
    def test_only_itemstatcost_names_the_old_pierce_stat(self):
        d.need(self)
        found = {p.name: n for p in sorted((d.DATA / "global/excel").rglob("*.txt"))
                 if (n := len(re.findall(rf"\b{OLD}\b", p.read_text(encoding="latin-1"))))}
        self.assertEqual(found, {"itemstatcost.txt": 1})

    def test_old_stat_row_stays_for_saved_items(self):
        d.need(self)
        ids = {r["Stat"]: r for r in d.rows("itemstatcost")}
        self.assertEqual((ids[OLD]["*ID"], ids[OLD]["Save Bits"]), ("478", "8"))
        self.assertEqual(ids[NEW]["*ID"], "366")
        source = (d.ROOT / "plugin/core-rules/item/crushing_blow.cpp").read_text(encoding="utf-8")
        self.assertIn(f"StatPhysPierce = {ids[NEW]['*ID']};", source)

    def test_grants_use_the_stat_hits_read(self):
        d.need(self)
        props = {r["code"]: r for r in d.rows("properties")}
        self.assertEqual(props["pierce-phys"]["stat1"], NEW)
        skills = {r["skill"]: r for r in d.rows("skills")}
        for skill, cell in (("Penetrate", "passivestat2"), ("Berserk", "aurastat3"), ("Summon Fenris", "passivestat4"),
                            ("Blade Sentinel", "passivestat2"), ("Delirium Form", "aurastat1")):
            self.assertEqual(skills[skill][cell], NEW, skill)
        self.assertEqual(skills["Blade Sentinel"]["passivecalc2"], f"stat('{NEW}'.accr) / 2")

    def test_missile_to_hit_cells_match_the_host_check(self):
        d.need(self)
        skills = {r["skill"]: r for r in d.rows("skills")}
        for skill, cells in {"Magic Arrow": ("10", "9"), "Fire Arrow": ("10", "10"), "Cold Arrow": ("10", "10"),
                             "Multiple Shot": ("8", "6"), "Strafe": ("80", "6"), "Split Throw": ("40", "15"),
                             "Double Throw": ("35", "15"), "Blade Fury": ("60", "15")}.items():
            row = skills[skill]
            self.assertEqual((row["ToHit"], row["LevToHit"], row["ToHitCalc"]), (*cells, ""), skill)
        mastery = skills["Throwing Mastery"]
        self.assertEqual((mastery["passivestat1"], mastery["passivecalc1"]), ("passive_mastery_throw_th", "ln12"))
        self.assertEqual(int(mastery["Param1"]) + 19 * int(mastery["Param2"]), 220)
        source = (d.ROOT / "plugin/core-rules/missile/attack_rating.cpp").read_text(encoding="utf-8")
        stat = next(r["*ID"] for r in d.rows("itemstatcost") if r["Stat"] == "passive_mastery_throw_th")
        self.assertIn(f"StatThrowToHit = {stat};", source)


if __name__ == "__main__":
    unittest.main()
