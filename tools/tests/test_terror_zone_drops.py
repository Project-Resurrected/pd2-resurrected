"""D2R raises a Terror Zone boss's treasure class by walking down the table (0x397290): while the next row has the same
`group` and a `level` the monster reaches, it takes that row. The rows of one difficulty must not run on into the next one's."""
import re
import unittest

import data_tables


class TerrorZoneDrops(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        self.rows = data_tables.rows("treasureclassex")
        self.at = {r["Treasure Class"]: i for i, r in enumerate(self.rows)}

    def raised(self, name, level):
        i = self.at[name]
        while (group := self.rows[i]["group"]) not in ("", "0") and i + 1 < len(self.rows):
            following = self.rows[i + 1]
            if following["group"] != group or int(following["level"] or 0) > level:
                break
            i += 1
        return self.rows[i]["Treasure Class"]

    def test_every_boss_class_is_the_pick_at_its_own_level(self):
        # #3804: at level 48 Andariel, Blood Raven, Griswold, the Smith and the Countess took the first Nightmare class
        used = {r[c] for table in ("monstats", "superuniques") for r in data_tables.rows(table) for c in r
                if c and c.startswith(("TreasureClassDesecrated", "TC")) and "Desecrated" in c and r[c]}
        checked = 0
        for first in sorted(used):
            if not (stem := re.fullmatch(r"(.+ Desecrated) A", first)) or first.startswith("Act "):
                continue
            for name in (f"{stem[1]} {letter}" for letter in "ABCDEFGHI"):
                if name in self.at:
                    checked += 1
                    self.assertEqual(self.raised(first, int(self.rows[self.at[name]]["level"])), name, first)
        self.assertGreater(checked, 90)


if __name__ == "__main__":
    unittest.main()
