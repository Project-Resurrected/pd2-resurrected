"""#3846, #4115: tooltip numbers that were a level, a cap or a bonus away from the skill's own formula."""
import json
import re
import unittest

import data_tables as dt

SAME = [  # tooltip cell, the skill, the cell the skill uses, how the tooltip writes it
    ("cold mastery", "desccalca1", "Cold Mastery", "passivecalc1", "{}"), ("shadow master", "desccalca3", "Shadow Master", "passivecalc1", "{}"),
    ("shadow warrior", "desccalca3", "Shadow Warrior", "aurastatcalc2", "{}"), ("attract", "desccalca2", "Attract", "auralencalc", "{}"),
    ("inferno", "desccalca2", "Inferno", "calc1", "({})*2"), ("wearwolf", "desccalca5", "Wearwolf", "localdelay", "{}"),
    ("wearbear", "desccalca5", "Wearbear", "localdelay", "{}"), ("summon spirit wolf", "desccalca2", "Summon Spirit Wolf", "petmax", "{}"),
    ("summon fenris", "desccalca1", "Summon Fenris", "petmax", "{}"),  # #4115: with the wolves of Athena's Wrath, Fenris and Denmother
]


class SkilldescMatchesSkill(unittest.TestCase):
    def setUp(self):
        dt.need(self)
        self.desc = {r["skilldesc"].lower(): r for r in dt.committed_rows("skilldesc")}
        self.skills = {r["skill"]: r for r in dt.committed_rows("skills")}
        self.texts = {folder: {e["Key"]: e for f in sorted((dt.DATA / f"local/lng/{folder}").glob("*.json"))
                               for e in json.loads(f.read_text(encoding="utf-8-sig"))} for folder in ("strings", "strings-legacy")}

    def test_the_line_uses_the_skills_formula(self):
        for row, cell, skill, source, written in SAME:
            self.assertEqual(self.desc[row][cell], written.format(self.skills[skill][source]), (row, cell))

    def test_mind_blast_has_the_skills_radius_cap(self):
        cap = re.search(r", (\d+)\)$", self.skills["Mind Blast"]["aurarangecalc"])[1]
        self.assertIn(f", {cap})", self.desc["mind blast"]["dsc2calca1"])

    def test_own_damage_of_holy_shock_has_the_minimum_the_skill_gives(self):
        self.assertEqual(self.skills["Holy Shock"]["passivecalc1"], self.skills["Holy Fire"]["passivecalc1"])
        self.assertEqual(self.desc["holy shock"]["desccalca3"], self.desc["holy fire"]["desccalca3"])

    def test_wolves_count_the_grizzly_bonus_they_get(self):
        for row, skill in (("summon spirit wolf", "Summon Spirit Wolf"), ("summon fenris", "Summon Fenris")):
            self.assertEqual(self.skills[skill]["passivestat3"], "damagepercent")
            self.assertEqual([self.desc[row][f"desccalc{x}4"] for x in "ab"], ["pnma*(100+pst3)/100", "pxma*(100+pst3)/100"], row)

    def test_decoy_shows_the_attack_rating_it_gets(self):
        self.assertEqual(self.skills["Dopplezon"]["passivestat1"], "tohit")
        self.assertEqual(self.desc["dopplezonnew"]["desccalca3"], "pst1")

    def test_feral_rage_speed_is_the_first_and_the_last_charge(self):  # its aurastats count charges as the level, up to calc2
        skill, row = self.skills["Feral Rage"], self.desc["feral rage"]
        self.assertEqual((skill["aurastat1"], skill["aurastatcalc1"], skill["calc2"]), ("velocitypercent", "dm34", "lvl/par7 + par8"))
        low, high = int(skill["Param3"]), int(skill["Param4"])

        def speed(charges):
            return 110 * charges * (high - low) // (100 * (charges + 6)) + low

        for level, charges in ((1, 3), (10, 8), (20, 13)):
            names = {"clc2": level // int(skill["Param7"]) + int(skill["Param8"]), "par3": low, "par4": high}
            shown = [eval(row[c].replace("/", "//"), {}, names) for c in ("desccalca4", "desccalcb4")]
            self.assertEqual(shown, [speed(1), speed(charges)], level)

    def test_every_skill_with_a_delay_shows_it(self):  # the Warlock's rows are D2R's own
        for name, skill in self.skills.items():
            row = self.desc.get(skill["skilldesc"].lower())
            if row and skill["charclass"] and skill["charclass"] != "war" and skill["localdelay"].isdigit():
                shown = [row[f"{p}calca{i}"] for p, n in (("desc", 6), ("dsc2", 5)) for i in range(1, n + 1)
                         if row[f"{p}line{i}"] and row[f"{p}texta{i}"] == "StrCooldown"]
                self.assertEqual(shown, [skill["localdelay"]], name)

    def test_the_bonus_list_names_its_own_skill(self):
        texts = self.texts["strings"]
        for row in self.desc.values():
            if row["dsc3line1"] == "40" and row["dsc3textb1"]:
                self.assertEqual(texts[row["dsc3textb1"]]["enUS"].strip(), texts[row["str name"]]["enUS"].strip(), row["skilldesc"])

    def test_no_line_twice_and_no_bonus_of_nothing(self):
        row = self.desc["corpse explosion"]
        self.assertEqual([row[f"{p}texta{i}"] for p in ("desc", "dsc2") for i in range(1, 5) if row[f"{p}line{i}"]].count("StrSkill3"), 1)
        for name, line, skill, param in (("valkyrie", 2, "Valkyrie", "Param8"), ("freezing arrow", 4, "Freezing Arrow", "Param7")):
            self.assertIn(self.skills[skill][param], ("", "0"))
            self.assertEqual(self.desc[name][f"dsc3line{line}"], "", name)

    def test_texts_say_when_the_number_changes(self):
        self.assertEqual(self.skills["Shock Wave"]["calc1"], "min(4+lvl/4, 8)")
        self.assertIn("(lvl * 5) / 2", self.skills["Joust"]["localdelay"])  # level with items, not base points
        for folder, texts in self.texts.items():
            for lang in ("enUS", "deDE", "koKR"):
                self.assertIn("every 4 Levels", texts["StrExtraShockWave"][lang], (folder, lang))
                self.assertIn("per level", texts["StrJoustReducedCd"][lang], (folder, lang))

    def test_firestorm_text_names_only_what_grows(self):  # #4052: the fire crawls at one speed, only its range has a level in it
        maker = {r["Missile"]: r for r in dt.committed_rows("missiles")}[self.skills["Firestorm"]["srvmissilea"]]
        self.assertEqual((maker["VelLev"], maker["Vel"]), ("", maker["MaxVel"]))
        self.assertIn("lvl", maker["Range"])
        for folder, texts in self.texts.items():
            for lang, text in texts[self.desc["firestorm"]["str long"]].items():
                if lang not in ("id", "Key"):
                    self.assertNotIn("speed", text, (folder, lang))
                    self.assertIn("fire range increases per level", text, (folder, lang))


if __name__ == "__main__":
    unittest.main()
