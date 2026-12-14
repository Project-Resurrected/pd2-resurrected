"""Infernal Descent's PD2R ids (#3360) are free in the committed tables: skills 683/684, missiles 1126/1127, the
`wildimp` monstats row and the `demonimp` pettype row, and infernal_descent.cpp's skill ids name its rows."""
import re
import unittest
from collections import Counter
from pathlib import Path

import data_tables as d

SRC = Path(__file__).resolve().parents[2] / "plugin/core-rules/missile/infernal_descent.cpp"


class InfernalDescentIds(unittest.TestCase):
    def setUp(self):
        d.need(self)

    def assert_unique(self, values, label):
        dupes = sorted(v for v, n in Counter(values).items() if n > 1)
        self.assertEqual(dupes, [], f"{label} collide")

    def test_skill_ids(self):
        rows = d.rows("skills")
        self.assertEqual([i for i, r in enumerate(rows) if r["*Id"] != str(i)], [], "skills *Id off its row")
        self.assert_unique([r["skill"] for r in rows], "skills names")
        by_id = {r["*Id"]: r["skill"] for r in rows}
        self.assertEqual(by_id["683"], "Infernal Descent")
        self.assertEqual(by_id["684"], "Infernal Imp Missile")
        found = dict(re.findall(r"(Skill\w+) = (\d+);", SRC.read_text("utf-8")))
        self.assertEqual(by_id[found["SkillDescent"]], "Infernal Descent")
        self.assertEqual(by_id[found["SkillImpMissile"]], "Infernal Imp Missile")

    def test_missile_ids(self):
        rows = d.rows("missiles")
        self.assert_unique([r["Missile"] for r in rows], "missile names")
        # The id is the row's position; the *ID note must say the same, or two rows read as one id.
        self.assertEqual([i for i, r in enumerate(rows) if r["*ID"] != str(i)], [], "missiles *ID off its row")
        self.assertEqual((rows[1126]["Missile"], rows[1127]["Missile"]), ("infernalmeteorcenter", "infernalimpbolt"))

    def test_monster_and_pet_type_rows(self):
        ids = [r["Id"] for r in d.rows("monstats") if r["Id"] != "Expansion"]  # D2R skips the Expansion row
        self.assertEqual(ids.count("wildimp"), 1)
        pets = [r["pet type"] for r in d.rows("pettype")]
        self.assert_unique(pets, "pet types")
        self.assertIn("demonimp", pets)
        skills = {r["skill"]: r["pettype"] for r in d.rows("skills")}
        self.assertEqual(skills["Infernal Descent"], "demonimp")

    def test_synergies(self):
        """Tainted: impact and imps +5; Blood Boil: impact +10, imps +5; Demonic Mastery: imps +10 (hard points)."""
        skill = next(r for r in d.rows("skills") if r["skill"] == "Infernal Descent")
        tainted, boil, mastery = (f"skill('{n}'.blvl)" for n in ("Summon Tainted", "Blood Boil", "Demonic Mastery"))
        self.assertEqual(skill["EDmgSymPerCalc"], f"{tainted}*par8+{boil}*par9")
        imps = f"((100+{tainted}*par8+{boil}*par6+{mastery}*par7)*4)/(100+{tainted}*par8+{boil}*par9)"
        fm = "(100+stat('passive_fire_mastery'.accr))/100"  # the caster's fire mastery, once (#3363)
        self.assertEqual((skill["aurastatcalc1"], skill["aurastatcalc2"]), (f"(edmn*{imps})*{fm}", f"(edmx*{imps})*{fm}"))
        desc = next(r for r in d.rows("skilldesc") if r["skilldesc"] == "infernal descent")
        self.assertEqual((desc["desccalca4"], desc["desccalcb4"]), (f"enma*{imps}", f"exma*{imps}"))
        lines = [(desc[f"dsc3texta{i}"], desc[f"dsc3textb{i}"], desc[f"dsc3calca{i}"]) for i in (2, 3, 4, 5)]
        self.assertEqual(lines, [("StrInfernalSynBoth", "SummonTaintedName", "par8"),
                                 ("StrInfernalSynImpact", "BloodBoilName", "par9"),
                                 ("StrInfernalSynImps", "BloodBoilName", "par6"),
                                 ("StrInfernalSynImps", "DemonicMasteryName", "par7")])

    def test_synergy_damage(self):
        """The committed calcs, evaluated: each synergy alone, none and all at 20; fire mastery multiplies the bolt."""
        skill = next(r for r in d.rows("skills") if r["skill"] == "Infernal Descent")
        desc = next(r for r in d.rows("skilldesc") if r["skilldesc"] == "infernal descent")
        base = 53  # any impact damage before synergies

        def damage(tainted=0, boil=0, mastery=0, fire=0):
            hard = {"Summon Tainted": tainted, "Blood Boil": boil, "Demonic Mastery": mastery}

            def calc(text, **env):
                text = re.sub(r"skill\('([^']+)'\.blvl\)", lambda m: str(hard[m[1]]), text)
                text = text.replace("stat('passive_fire_mastery'.accr)", str(fire)).replace("/", "//")
                pars = {f"par{i}": int(skill[f"Param{i}"]) for i in (6, 7, 8, 9)}
                return eval(text, {}, {**pars, **env})

            impact = base * (100 + calc(skill["EDmgSymPerCalc"])) // 100
            bolt = calc(skill["aurastatcalc1"], edmn=impact)
            self.assertEqual(calc(desc["desccalca4"], enma=impact) * (100 + fire) // 100, bolt)  # tooltip agrees
            return impact * 100 / base, bolt * 100 / (4 * base)  # percent of no-synergy damage

        self.assertEqual(damage(), (100, 100))
        for got, want in ((damage(tainted=20), (200, 200)), (damage(boil=20), (300, 200)),
                          (damage(mastery=20), (100, 300)), (damage(20, 20, 20), (400, 500))):
            for g, w in zip(got, want):
                self.assertAlmostEqual(g, w, delta=1)  # integer truncation
        self.assertAlmostEqual(damage(20, 20, 20, fire=50)[1], 750, delta=1)


if __name__ == "__main__":
    unittest.main()
