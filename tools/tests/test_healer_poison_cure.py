"""Healers cure a state only while it is curable in states.txt (#1642, #3381): a PD2 merge that brings PD2's blank cells back breaks every healer.

PD2's NPC heal (1.13c D2Game +0xbd490) removes poison and the curable states, and PD2's patch at D2Game +0xbd564
(ProjectDiablo.dll 0x1037f510) also removes battlecry, openwounds, freeze, cold and blood_mana. D2R's heal removes
only the curable states, so each of these must be curable here."""
import unittest

import data_tables

PD2_HEALER_CURES = ("poison", "freeze", "cold", "openwounds", "battlecry", "blood_mana")


class HealerCures(unittest.TestCase):
    def test_pd2_healer_cures_are_curable(self):
        data_tables.need(self)
        curable = {r["state"]: r["curable"] for r in data_tables.rows("states")}
        for state in PD2_HEALER_CURES:
            with self.subTest(state=state):
                self.assertEqual(curable.get(state), "1", f"{state}.curable reset: healers stop curing it (#1642, #3381)")


if __name__ == "__main__":
    unittest.main()
