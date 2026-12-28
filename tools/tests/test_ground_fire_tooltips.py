"""#3923: a ground fire's tooltip counts the fire skill damage bonus only when the fire gets it."""
import unittest

import data_tables


class GroundFireTooltips(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        self.desc = {r["skilldesc"].lower(): r for r in data_tables.rows("skilldesc")}
        self.missiles = {r["Missile"].lower(): r for r in data_tables.rows("missiles")}

    def test_the_bonus_is_shown_only_for_a_fire_that_gets_it(self):
        # D2R's missile fill (0x3bf9b0): a row with a Skill deals the skill's damage; its own damage needs ApplyMastery
        for name, line in (("armageddon", 1), ("armageddon selfaura", 1), ("molten boulder", 2), ("meteor", 2),
                           ("fire arrow", 2)):
            row = self.desc[name]
            self.assertEqual(row[f"desctexta{line}"], "StrSkillFireDamageAveragePerSecond", name)
            fire = self.missiles[row["descmissile1"].lower()]
            gets = fire["ApplyMastery"] == "1" or bool(fire["Skill"])
            for column, code in ((f"desccalca{line}", "m1eo"), (f"desccalcb{line}", "m1ey")):
                bonus = "*(mael+100)/100" if gets else ""
                self.assertEqual(row[column], f"{code}*25*3{bonus}/256", (name, column))


if __name__ == "__main__":
    unittest.main()
