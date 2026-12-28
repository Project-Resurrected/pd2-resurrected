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

    def test_the_knights_have_the_curse_where_d2r_casts_it(self):
        # #3879: D2R's Oblivion Knight think (0x5b7120) casts Skill6 by aip4's chance. Skill4 it casts only when the skill
        # names a target state, and MonCurseCast names none.
        data_tables.need(self)
        skills = {r["skill"]: r for r in data_tables.rows("skills")}
        self.assertFalse(skills["MonCurseCast"]["auratargetstate"])
        knights = [r for r in data_tables.rows("monstats")
                   if r["AI"] == "OblivionKnight" and "MonCurseCast" in [r[f"Skill{n}"] for n in range(1, 9)]]
        self.assertEqual(len(knights), 16)
        for knight in knights:
            with self.subTest(monster=knight["Id"]):
                self.assertEqual([knight[c] for c in ("Skill6", "Sk6mode", "Sk6lvl")], ["MonCurseCast", "S2", "3"])
                self.assertGreater(int(knight["aip4(H)"]), 0)


if __name__ == "__main__":
    unittest.main()
