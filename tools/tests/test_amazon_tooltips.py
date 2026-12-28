"""#3922: Exploding Arrow's tooltip shows its main explosion's radius, and Dodge's text names missiles too."""
import json
import unittest

import data_tables


class AmazonTooltips(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        self.desc = {r["skilldesc"].lower(): r for r in data_tables.rows("skilldesc")}
        self.skills = {r["skill"]: r for r in data_tables.rows("skills")}
        self.missiles = {r["Missile"].lower(): r for r in data_tables.rows("missiles")}

    def test_an_arrows_radius_is_that_of_its_main_explosion(self):
        # D2R's srvhit 1 (0x45bc40): the missile's sHitPar1, and only when that is blank the skill's calc1
        for skill in ("Exploding Arrow", "Freezing Arrow"):
            row = self.skills[skill]
            blast = self.missiles[row["srvmissile"].lower()]["HitSubMissile1"].lower()
            self.assertEqual(self.missiles[blast]["pSrvHitFunc"], "1", blast)
            own = self.missiles[blast]["sHitPar1"] not in ("", "0")
            radius = f"miss('{blast}'.hpa1)" if own else f"({row['calc1']})"
            shown = self.desc[row["skilldesc"].lower()]
            self.assertEqual((shown["dsc2calca1"], shown["dsc2calcb1"]), (f"{radius}*2", "3"), skill)

    def test_dodge_says_it_works_on_missiles(self):
        given = {self.skills["Dodge"][f"passivestat{i}"] for i in range(1, 15)}
        self.assertLessEqual({"passive_dodge", "passive_avoid"}, given)  # melee, ranged
        key = self.desc["dodge"]["str long"]
        for folder in ("strings", "strings-legacy"):
            path = data_tables.DATA / "local/lng" / folder / "skills.json"
            text = {r["Key"]: r["enUS"] for r in json.loads(path.read_text("utf-8-sig"))}
            self.assertIn("melee or missile attack", text[key], folder)


if __name__ == "__main__":
    unittest.main()
