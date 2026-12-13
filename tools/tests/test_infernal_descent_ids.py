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


if __name__ == "__main__":
    unittest.main()
