"""#4009: tooltips of the skills only items give: the curses from charges, and the Cow, Delirium and Vampire Form."""
import unittest

import data_tables as dt

CURSES = {"AmpDmg Proc", "Weaken Proc", "Iron Maiden Proc", "Life Tap Proc", "LowRes Proc"}
LINES = [f"{part}{{}}{n}" for part, count in (("desc", 6), ("dsc2", 5), ("dsc3", 7)) for n in range(1, count + 1)]


def cells(row, line):
    return {kind: row.get(line.format(kind), "") for kind in ("line", "texta", "textb", "calca")}


class ItemSkillTooltips(unittest.TestCase):
    def setUp(self):
        dt.need(self)
        self.skills = {r["skill"]: r for r in dt.committed_rows("skills")}
        self.desc = {r["skilldesc"].lower(): r for r in dt.committed_rows("skilldesc")}

    def shown(self, name):
        row = self.desc[self.skills[name]["skilldesc"].lower()]
        return [c for c in (cells(row, line) for line in LINES) if c["line"]]

    def test_the_radius_is_the_curses_own(self):
        for name in CURSES:
            self.assertEqual(self.skills[name]["aurarangecalc"].strip(), "par1", name)
            self.assertEqual([c["calca"] for c in self.shown(name) if c["texta"] == "StrSkillRadiusSingular"], ["par1*2"], name)

    def test_no_bonus_the_curse_does_not_get(self):
        for name in CURSES:
            self.assertNotIn("CurMas", " ".join(self.skills[name].values()), name)
            texts = {c["texta"] for c in self.shown(name)} | {c["textb"] for c in self.shown(name)}
            self.assertFalse(texts & {"Sksyn", "CurseMastery"}, name)

    def test_no_line_about_base_levels(self):  # they count every level, and an item's skill has no base level
        for name in CURSES:
            self.assertNotIn("blvl", " ".join(self.skills[name].values()), name)
            self.assertFalse({c["texta"] for c in self.shown(name)} & {"StrAmpDmgPhysRes", "StrLifeTapInc", "StrLowerResDesc"}, name)

    def test_the_forms_show_their_cooldown(self):
        for name in ("Cow Form", "Delirium Form", "Vampire Form"):
            shown = [c["calca"] for c in self.shown(name) if c["texta"] == "StrCooldown"]
            self.assertEqual(shown, [self.skills[name]["localdelay"]], name)


if __name__ == "__main__":
    unittest.main()
