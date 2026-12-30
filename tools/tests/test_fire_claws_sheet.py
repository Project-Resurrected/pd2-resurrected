"""#4006: the character screen scales the weapon's damage by SrcDam / 128, so a blank SrcDam hides the weapon; the hit reads a blank as 128."""
import unittest

import data_tables

# descdam ids whose line multiplies the weapon's damage by the skill's SrcDam (1 and 19 also have a two-weapon form)
WEAPON_LINES = {"1", "7", "13", "19", "24"}


class FireClawsSheet(unittest.TestCase):
    def test_fire_claws_shows_the_whole_weapon(self):
        data_tables.need(self)
        row = next(r for r in data_tables.rows("skills") if r["skill"] == "Fire Claws")
        self.assertEqual(row["SrcDam"], "128")

    def test_every_weapon_line_has_a_weapon_share(self):
        data_tables.need(self)
        line = {r["skilldesc"]: r["descdam"] for r in data_tables.rows("skilldesc")}
        blank = [r["skill"] for r in data_tables.rows("skills")
                 if r["charclass"] and line.get(r["skilldesc"]) in WEAPON_LINES and r["SrcDam"] in ("", "0")]
        self.assertEqual(blank, [])


if __name__ == "__main__":
    unittest.main()
