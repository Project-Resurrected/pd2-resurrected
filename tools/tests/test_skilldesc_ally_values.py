"""#3895: tooltip lines for allies, curses and summons that did not match what the skill gives them."""
import unittest

import data_tables as dt


class SkilldescAllyValues(unittest.TestCase):
    def setUp(self):
        dt.need(self)
        self.desc = {r["skilldesc"].lower(): r for r in dt.committed_rows("skilldesc")}
        self.skills = {r["skill"]: r for r in dt.committed_rows("skills")}

    def test_party_damage_is_half_of_what_the_skill_puts_on_an_ally(self):
        for name, stats in (("Enchant", ["firemindam", "firemaxdam"]), ("Frozen Armor", ["coldmindam", "coldmaxdam"])):
            skill = self.skills[name]
            row = self.desc[skill["skilldesc"].lower()]
            self.assertEqual([skill[f"aurastat{i}"] for i in (1, 2)], stats)
            for i, x in ((1, "a"), (2, "b")):
                given = skill[f"aurastatcalc{i}"]
                self.assertEqual(row[f"desccalc{x}4"], f"{given} / 2", name)  # the ally's own mastery comes on top, not the caster's
                self.assertIn("_mastery'.accr", row[f"desccalc{x}5"], name)  # the caster's own line keeps it

    def test_dark_pact_radius_grows_by_one_per_curse(self):  # curses.cpp ApplyDarkPact: calc1 + curses - 1
        self.assertEqual(self.skills["Dark Pact"]["calc1"], "4")
        self.assertEqual(self.desc["dark pact"]["desccalca4"], "100/clc1")

    def test_skeleton_mastery_names_every_pet_it_gives_life(self):
        life = "skill('Skeleton Mastery'.lvl) * skill('Skeleton Mastery'.par1) * 256"
        for name in ("Raise Skeleton", "Summon Resist", "Raise Skeletal Mage"):
            self.assertEqual((self.skills[name]["passivestat1"], self.skills[name]["passivecalc1"]), ("maxhp", life), name)
        row = self.desc["skeleton mastery"]
        shown = {row[f"desctexta{i}"]: row[f"desccalca{i}"] for i in range(1, 7) if row[f"descline{i}"] == "74"}
        self.assertEqual([shown.get(k) for k in ("StrSkill95", "StrSkill96")], ["lvl*par1"] * 2)  # Skeletons: Life, Magi: Life


if __name__ == "__main__":
    unittest.main()
