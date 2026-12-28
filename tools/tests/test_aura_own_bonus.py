"""#3997: plugin/core-rules/skill/aura_own_bonus.cpp sets an aura's passive stats on the list that already holds the aura's
own stats on the caster, so no aura may have the same stat in both."""
import unittest

import data_tables

AURA = "65"  # srvdofunc
# D2R's aura pass runs this stat as an action (it shortens curses and poison, 3.4 0x561de0) and never puts it on the list
ACTION = "item_poisonlengthresist"


class AuraOwnBonus(unittest.TestCase):
    def test_a_passive_stat_never_replaces_the_auras_own(self):
        data_tables.need(self)
        seen = {}
        for row in data_tables.rows("skills"):
            if row["srvdofunc"] != AURA or not row["passivestate"]:
                continue
            passive = {row[f"passivestat{i}"] for i in range(1, 15)} - {""}
            own = {row[f"aurastat{i}"] for i in range(1, 7)} - {"", ACTION}
            self.assertEqual(passive & own, set(), row["skill"])
            seen[row["skill"]] = passive
        self.assertEqual(seen["Resist Fire"], {"maxfireresist"})
        self.assertEqual(seen["Vigor"], {"item_fastermovevelocity"})
        self.assertEqual(seen["Cleansing"], {"curse_resistance", ACTION})


if __name__ == "__main__":
    unittest.main()
