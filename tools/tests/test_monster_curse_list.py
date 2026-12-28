"""core-rules' srvdo 112 looks its curses up by name (#2003): a renamed or dropped row would leave the knights silent."""
import re
import unittest
from pathlib import Path

import data_tables

SOURCE = Path(__file__).resolve().parents[2] / "plugin" / "core-rules" / "skill" / "monster_curse.cpp"


class MonsterCurseList(unittest.TestCase):
    def test_names_are_curse_rows(self):
        data_tables.need(self)
        names = re.findall(r'"(\w+)"', re.search(r"Curses\[\] = \{([^}]*)\};", SOURCE.read_text(encoding="utf-8")).group(1))
        self.assertEqual(len(names), 4)
        rows = {r["skill"]: r for r in data_tables.rows("skills")}
        for name in names:
            self.assertIn(name, rows)
            self.assertTrue(rows[name]["auratargetstate"], name)
            self.assertTrue(rows[name]["aurastat1"], name)

    def test_the_knights_have_what_the_close_range_curse_reads(self):
        # #3879: skill/oblivion_knight_curse.cpp casts a Skill4 that names no target state, by aip1 (distance) and aip4 (chance).
        data_tables.need(self)
        skills = {r["skill"]: r for r in data_tables.rows("skills")}
        self.assertFalse(skills["MonCurseCast"]["auratargetstate"])
        self.assertEqual(skills["MonCurseCast"]["srvdofunc"], "112")
        self.assertEqual([r["AI"] for r in data_tables.rows("monai")].index("OblivionKnight"), 74)
        knights = {r["Id"]: r for r in data_tables.rows("monstats") if r["AI"] == "OblivionKnight" and r["Skill4"] == "MonCurseCast"}
        self.assertEqual(len(knights), 16)
        always = {"voidKnightPoison", "voidKnightFire", "voidKnightCorridor", "voidKnightCold", "voidKnightPhys"}
        for name, knight in knights.items():
            with self.subTest(monster=name):
                self.assertEqual([knight[c] for c in ("aip1", "aip1(N)", "aip1(H)")], ["6", "7", "8"])
                self.assertEqual([knight[c] for c in ("aip4", "aip4(N)", "aip4(H)")], ["100" if name in always else "50"] * 3)
                self.assertEqual(knight["Skill6"], "", "D2R's ranged branch curses with Skill6, PD2's does not curse")

    def test_the_four_states_are_the_curses_own(self):
        data_tables.need(self)
        source = SOURCE.with_name("oblivion_knight_curse.cpp").read_text(encoding="utf-8")
        ids = [int(n) for n in re.search(r"CurseStates\[\] = \{([^}]*)\};", source).group(1).split(",")]
        states = [r["state"] for r in data_tables.rows("states")]
        skills = {r["skill"]: r for r in data_tables.rows("skills")}
        self.assertEqual([states[n] for n in ids],
                         [skills[s]["auratargetstate"] for s in ("MonAmplifyDamage", "MonWeaken", "MonLowerRes", "MonDecrepify")])


if __name__ == "__main__":
    unittest.main()
