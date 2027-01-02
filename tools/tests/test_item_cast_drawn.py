"""#4133: an item's Frozen Orb on striking is drawn.

D2R's client (95032 0x216d20) runs ItemCltEffect's function for such a cast and makes the row's cltmissile. 117 is empty in D2R,
so a row with 117 draws its cltmissile alone. PD2's 117 falls back to cltmissilea, the only one Frozen Orb has.
"""
import unittest

import data_tables

# table: the columns of its properties and their skills
SOURCES = {
    "uniqueitems": [(f"prop{i}", f"par{i}") for i in range(1, 13)],
    "setitems": [(f"prop{i}", f"par{i}") for i in range(1, 10)],
    "runes": [(f"T1Code{i}", f"T1Param{i}") for i in range(1, 8)],
    "magicsuffix": [(f"mod{i}code", f"mod{i}param") for i in range(1, 4)],
}
WITH_TARGET = ("hit-skill", "att-skill")


class ItemCastDrawn(unittest.TestCase):
    def test_every_skill_cast_at_a_target_makes_something_on_the_client(self):
        data_tables.need(self)
        skills = [r for r in data_tables.rows("skills") if r["skill"] != "Expansion"]
        ids = {r["skill"].lower(): i for i, r in enumerate(skills)}
        cast = set()
        for table, columns in SOURCES.items():
            for row in data_tables.rows(table):
                for prop, param in columns:
                    if row[prop].lower() in WITH_TARGET:
                        skill = row[param].strip()
                        cast.add(int(skill) if skill.isdigit() else ids[skill.lower()])
        self.assertIn(ids["frozen orb"], cast)
        hidden = [skills[i]["skill"] for i in sorted(cast)
                  if skills[i]["ItemCltEffect"] == "117" and not skills[i]["cltmissile"]]
        self.assertEqual(hidden, [])

    def test_frozen_orb_uses_its_own_client_function(self):
        data_tables.need(self)
        row = next(r for r in data_tables.rows("skills") if r["skill"] == "Frozen Orb")
        self.assertEqual((row["ItemCltEffect"], row["cltdofunc"], row["cltmissilea"]), ("", "29", "frozenorb"))


if __name__ == "__main__":
    unittest.main()
