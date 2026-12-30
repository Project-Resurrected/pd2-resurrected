"""The leap speed penalty of a chill and of Decrepify fits the bits it is sent in (#3932)."""
import re
import unittest

import data_tables

CHILL = -50  # what a chill takes off a player's speed (D2R 95032, 0x449fa4)
# Each curse's formula and its lowest value up to level 60, from its parameters
CURSES = {
    "Decrepify": ("0-min(par5 + blvl,60)", lambda par: -min(par[5] + 60, 60)),
    "MonDecrepify": ("par5", lambda par: par[5]),
    "Decrepify Proc": ("0-(par6 + lvl)", lambda par: -(par[6] + 60)),
}


class LeapSpeedSendBits(unittest.TestCase):
    def test_every_penalty_reaches_the_player_whole(self):
        data_tables.need(self)
        stat = next(r for r in data_tables.rows("itemstatcost") if r["Stat"] == "item_leap_speed")
        self.assertEqual(stat["Signed"], "1")
        lowest = -(1 << (int(stat["Send Bits"]) - 1))  # D2R's sender raises a lower value to this one
        chill = (data_tables.ROOT / "plugin/core-rules/item/patches.cpp").read_text(encoding="utf-8")
        factor = int(re.search(r"set\(flag, list, StatLeapSpeed, v \* (\d+), 0\)", chill).group(1))
        sent = {"chill": CHILL * factor}
        for row in data_tables.rows("skills"):
            for i in range(1, 7):
                if row[f"aurastat{i}"] == "item_leap_speed":
                    self.assertIn(row["skill"], CURSES)
                    formula, lowest_value = CURSES[row["skill"]]
                    self.assertEqual(row[f"aurastatcalc{i}"], formula, row["skill"])
                    sent[row["skill"]] = lowest_value({n: int(row[f"Param{n}"] or 0) for n in range(1, 9)})
        self.assertEqual(set(sent), {"chill", *CURSES})
        self.assertEqual({k: v for k, v in sent.items() if v < lowest}, {})


if __name__ == "__main__":
    unittest.main()
