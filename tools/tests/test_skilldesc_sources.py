"""#3789: these tooltips read the row the skill really uses, not one of the same name."""
import unittest

import data_tables


class SkilldescSources(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        self.desc = {r["skilldesc"].lower(): r for r in data_tables.rows("skilldesc")}
        self.skills = {r["skill"]: r for r in data_tables.rows("skills")}
        self.missiles = {r["Missile"].lower(): r for r in data_tables.rows("missiles")}

    def test_blade_sentinel_lasts_its_calc4(self):  # core-rules' blade_sentinel.cpp: "it lives out calc4"
        self.assertEqual(self.desc["blade sentinel"]["desccalca3"], "clc4")
        self.assertEqual(self.skills["Blade Sentinel"]["calc4"], "50")

    def test_a_fire_lasts_as_long_as_the_missile_on_the_ground(self):
        for desc, maker in (("immolation arrow", "immolationarrow"), ("blaze", "blaze2trail")):
            fire = self.missiles[maker]["HitSubMissile1"]
            self.assertEqual(self.desc[desc]["desccalca3"], f"miss('{fire}'.rang)")
            self.assertTrue(self.missiles[fire.lower()]["Range"].isdigit(), fire)

    def test_death_sentry_shows_the_damage_of_the_skill_its_trap_casts(self):
        cast = self.skills["Death Sentry"]
        self.assertEqual(cast["sumsk1calc"], "lvl")
        row = self.desc["death sentry"]
        got = [row[c] for c in ("desccalca2", "desccalcb2", "desccalca3", "desccalcb3")]
        self.assertEqual(got, [f"sklvl('{cast['sumskill1']}'.lvl.{c})" for c in ("enma", "exma", "pnma", "pxma")])


if __name__ == "__main__":
    unittest.main()
