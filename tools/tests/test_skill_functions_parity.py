"""The skill and missile rows #3611's core-rules hooks read: srvhit 50's debuffs, srvdo 55's damage, leftover D2R passives."""
import unittest

import data_tables as d

PD2_PASSIVES = 5  # PD2's skills.txt has passivestat1-5; D2R's has 14


class SkillFunctionsParity(unittest.TestCase):
    def setUp(self):
        d.need(self)
        self.skills = {row["skill"]: row for row in d.rows("skills")}

    def test_srvhit_50_missiles_name_a_debuff(self):
        states = {row["state"] for row in d.rows("states")}
        stats = {row["Stat"] for row in d.rows("itemstatcost")}
        used = set()
        for row in d.rows("missiles"):
            if row["pSrvHitFunc"] != "50":
                continue
            with self.subTest(missile=row["Missile"]):
                skill = self.skills[row["Skill"]]
                self.assertIn(skill["auratargetstate"], states - {""})
                self.assertIn(skill["aurastat1"], stats - {""})
                self.assertTrue(skill["aurastatcalc1"] and skill["auralencalc"])
            used.add(row["Skill"])
        self.assertLessEqual({"Arctic Blast", "Inferno", "Plague Poppy"}, used)

    def test_srvdo_55_damage(self):
        flat = {name: bool(row["MaxDam"] and row["EMax"]) for name, row in self.skills.items() if row["srvdofunc"] == "55"}
        self.assertEqual(flat, {"Corpse Explosion": True, "mon death sentry": True, "NihlathakCorpseExplosion": False})
        self.assertFalse(self.skills["NihlathakCorpseExplosion"]["MinDam"] or self.skills["NihlathakCorpseExplosion"]["EMin"])

    def test_no_leftover_d2r_passives(self):
        for name in ("Death Sentry", "Blade Sentinel", "Throwing Mastery"):
            row = self.skills[name]
            left = [c for i in range(PD2_PASSIVES + 1, 15) for c in (f"passivestat{i}", f"passivecalc{i}") if row[c]]
            self.assertEqual(left, [], name)
        sentry = self.skills["Death Sentry"]  # fire mastery once: srvdo 55's fire roll reads it from the trap
        self.assertEqual([sentry[f"passivestat{i}"] for i in range(1, 6)], ["passive_fire_mastery", "", "", "", ""])
        self.assertEqual([self.skills["Throwing Mastery"][f"Param{i}"] for i in (9, 10, 11)], ["", "", ""])

    def test_wolf_and_bear_switch_directly(self):
        for name in ("Wearwolf", "Wearbear"):  # docs/deviations/05-engine-cut.md
            self.assertEqual(self.skills[name]["Param12"], "1", name)


if __name__ == "__main__":
    unittest.main()
