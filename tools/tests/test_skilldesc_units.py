"""#3746, #4114: tooltip numbers have the unit PD2 prints: 256ths divided, flat bonuses without a percent sign, percents with one."""
import json
import re
import unittest

import data_tables as dt

FLAT = {  # line -> the stat the skill gives; each is a flat number (PD2's line functions 3, 4, 5 and 67 print no percent)
    "clay golem": ("dsc2texta3", "tohit"), "bloodgolem": ("dsc2texta2", "tohit"), "irongolem": ("dsc2texta2", "tohit"),
    "firegolem": ("dsc2texta2", "tohit"), "raise skeleton": ("desctexta5", "tohit"), "raise skeleton archer": ("desctexta3", "tohit"),
    "dopplezonnew": ("desctexta3", "tohit"), "shadow warrior": ("desctexta4", "tohit"), "shadow master": ("desctexta4", "tohit"),
    "summon spirit wolf": ("desctexta3", "tohit"), "summon fenris": ("desctexta3", "tohit"), "summon grizzly": ("desctexta3", "tohit"),
    "valkyrie": ("desctexta3", "tohit"), "inner sight": ("desctexta3", "armorclass"), "attract": ("desctexta4", "armorclass"),
}
MORE_FLAT = [("clay golem", "dsc2texta2"), ("bloodgolem", "dsc2texta1"), ("irongolem", "dsc2texta1"), ("firegolem", "dsc2texta1"),
             ("raise skeleton", "desctexta4"), ("raise skeleton archer", "desctexta2"), ("oak sage", "desctexta3"), ("revive", "dsc2texta1"),
             ("clay golem", "dsc3texta5"), ("bloodgolem", "dsc3texta4"), ("bloodgolem", "dsc3texta6"), ("irongolem", "dsc3texta3"),
             ("firegolem", "dsc3texta3"), ("firegolem", "dsc3texta4"), ("valkyrie", "dsc3texta5"), ("holy nova", "dsc3texta2"),
             ("holy nova", "dsc3texta3"), ("cycle of life", "desctexta2"), ("battle orders", "desctexta2"), ("battle orders", "desctexta3")]
PERCENT = [("golem mastery", "desctexta3"), ("wearbear", "dsc2texta3"), ("wearwolf", "dsc2texta3"), ("corpse explosion", "dsc2texta1"),
           ("firegolem", "desctexta4"), ("energy shield", "desctexta2"), ("energy shield selfaura", "desctexta2")]
CODES = {"74": 1, "75": 2, "76": 2}  # values D2R's line function prints into text a


class SkilldescUnits(unittest.TestCase):
    def setUp(self):
        dt.need(self)
        self.desc = {r["skilldesc"].lower(): r for r in dt.committed_rows("skilldesc")}
        self.texts = {folder: {e["Key"]: e for f in sorted((dt.DATA / f"local/lng/{folder}").glob("*.json"))
                               for e in json.loads(f.read_text(encoding="utf-8-sig"))} for folder in ("strings", "strings-legacy")}

    def label(self, row, column):
        return self.texts["strings"][self.desc[row][column]]["enUS"]

    def test_flat_numbers_have_no_percent_sign(self):
        for row, column in [(r, c) for r, (c, _) in FLAT.items()] + MORE_FLAT:
            self.assertNotIn("%%", self.label(row, column), (row, column))

    def test_a_number_says_what_it_is(self):
        """#4152: line functions 6 and 7 print the number and text a, so text a has to be more than the unit."""
        bare = [(r["skilldesc"], i) for r in dt.committed_rows("skilldesc") for i in range(1, 7)
                if r[f"descline{i}"] in ("6", "7") and self.texts["strings"][r[f"desctexta{i}"]]["enUS"].strip() == "percent"]
        self.assertEqual(bare, [])
        for row, line, text in (("warmth", 2, "Mana Recovery Rate: %+d%%"), ("iron skin", 1, "Defense: %+d%%")):
            self.assertEqual((self.desc[row][f"descline{line}"], self.label(row, f"desctexta{line}")), ("74", text))
            self.assertEqual(self.desc[row][f"desccalca{line}"], "ln12", row)

    def test_percents_have_their_sign(self):
        for row, column in PERCENT:
            self.assertIn("%%", self.label(row, column), (row, column))

    def test_vines_show_the_points_their_corpse_skill_heals(self):  # core-rules' srvst 83 adds calc1 to calc2 whole points
        skills = {r["skill"]: r for r in dt.rows("skills")}

        def values(calc, params):  # the formula with its Params filled in
            return re.sub(r"par(\d)", lambda m: skills[params][f"Param{m[1]}"], calc.lower())

        for row, vine, eater in (("cycle of life", "Cycle of Life", "CorpseCycler"), ("vines", "Vines", "VineCycler")):
            self.assertEqual(skills[eater]["srvstfunc"], "83", eater)
            self.assertIn(eater, [skills[vine][f"sumskill{i}"] for i in range(1, 6)])
            for shown, healed in (("desccalca2", "calc1"), ("desccalcb2", "calc2")):
                self.assertEqual(values(self.desc[row][shown], vine), values(skills[eater][healed], eater), (row, shown))

    def test_the_flat_lines_name_a_flat_stat(self):
        skills = {}
        for r in dt.rows("skills"):
            skills.setdefault(r["skilldesc"].lower(), r)
        for row, (_, stat) in FLAT.items():
            given = {v for k, v in skills[row].items() if re.fullmatch(r"(aura|passive)stat\d+", k)}
            self.assertIn(stat, given, row)

    def test_battle_orders_shows_the_points_it_gives(self):  # #4114: stats maxmana and maxhp are in 256ths
        skill = next(r for r in dt.rows("skills") if r["skill"] == "Battle Orders")
        given = {skill[f"aurastat{i}"]: skill[f"aurastatcalc{i}"] for i in (1, 2)}
        self.assertEqual(given, {"maxmana": "ln34 * 128", "maxhp": "ln34 * 256"})
        row = self.desc["battle orders"]
        self.assertEqual([(row[f"desctexta{i}"], row[f"desccalca{i}"]) for i in (2, 3)],
                         [("StrSkillMaxManaFlat", "ln34 / 2"), ("StrSkillMaxLifeFlat", "ln34")])
        for folder, texts in self.texts.items():
            for key in ("StrSkillMaxManaFlat", "StrSkillMaxLifeFlat"):
                for lang, text in texts[key].items():
                    if lang not in ("id", "Key"):
                        self.assertRegex(text, r"^[^%]+%\+d$", (folder, key, lang))

    def test_skeletal_mage_damage_is_the_missiles_damage(self):  # D2R's misscalc: edns and edxs are in 256ths
        missiles = {r["Missile"].lower(): r for r in dt.rows("missiles")}

        def value(calc):
            calc = re.sub(r"miss\('(\w+)'\.(edns|edxs)\)", lambda m: str(int(missiles[m[1]][{"edns": "EMin", "edxs": "EMax"}[m[2]]])
                                                                       << int(missiles[m[1]]["HitShift"])), calc)
            calc = re.sub(r"(skill|stat)\('[^']+'\.\w+\)", "0", calc)
            self.assertRegex(calc, r"^[\d+*/() ]+$")
            return eval(calc.replace("/", "//"))

        row = self.desc["raise skeletal mage"]
        got = {i: (value(row[f"desccalca{i}"]), value(row[f"desccalcb{i}"])) for i in range(3, 7)}
        self.assertEqual(got, {3: (4, 10), 4: (4, 7), 5: (1, 12), 6: (6, 6)})

    def test_golem_and_decrepify_lines_use_the_skills_own_formula(self):  # #3789
        skills = {r["skill"]: r for r in dt.rows("skills")}
        for skill, row, column in (("Clay Golem", "clay golem", "dsc2calca2"), ("BloodGolem", "bloodgolem", "dsc2calca1"),
                                   ("FireGolem", "firegolem", "dsc2calca1")):
            self.assertEqual(self.desc[row]["desccalca6"], skills[skill]["calc1"].strip(), row)  # life
            given = next(skills[skill][f"passivecalc{i}"] for i in range(1, 9) if skills[skill][f"passivestat{i}"] == "armorclass")
            self.assertRegex(self.desc[row][column], r"^\d+\+" + re.escape(given) + "$", row)
        self.assertEqual(self.desc["irongolem"]["desccalca6"], skills["Iron Golem" if "Iron Golem" in skills else "IronGolem"]["calc1"].strip())
        self.assertEqual(self.desc["decrepify"]["desccalca4"], skills["Decrepify"]["aurastatcalc1"])

    def test_aura_lines_say_which_damage_is_yours(self):
        for row, column in (("holy fire", "desctexta3"), ("holy freeze", "desctexta4"), ("holy shock", "desctexta3"), ("sanctuary", "desctexta3")):
            self.assertIn("to your attack", self.label(row, column))

    def test_no_stock_line_is_left_in_the_slot_pd2_does_not_have(self):  # Warlock rows are D2R's own
        used = {r["skilldesc"] for r in dt.committed_rows("skilldesc") if r["dsc2line5"]}
        self.assertEqual(used, {"miasma chains"})

    def test_new_texts_take_the_values_their_line_prints(self):
        rows = [(r["skilldesc"], r[f"{p}line{i}"], r[f"{p}texta{i}"]) for r in self.desc.values() for p in ("desc", "dsc2", "dsc3")
                for i in range(1, 8) if r.get(f"{p}line{i}") in CODES]
        for key in ("StrSkillMagicDamageToYourAttack", "StrSkillLifeHealedPerLevelFlat"):
            used = {f for _, f, a in rows if a == key}
            self.assertEqual(len(used), 1, key)
            for folder, texts in self.texts.items():
                for lang, text in texts[key].items():
                    if lang not in ("id", "Key"):
                        self.assertEqual(len(re.findall(r"%(?:\+?d|s)", text)), CODES[next(iter(used))], (folder, key, lang))


if __name__ == "__main__":
    unittest.main()
