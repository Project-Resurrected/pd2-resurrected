"""#3798: D2R reads the length of Howl's fear and Shock Wave's stun from calc cells, where 1.13c read the Params."""
import unittest

import data_tables

HIT = {"17": ("calc2", "calc3")}  # missiles pSrvHitFunc -> the skill's cells D2R reads: fear distance and fear time
DAMAGE = {"7": ("calc4",)}  # missiles pSrvDmgFunc: stun length
FROM = {"calc2": ("ln34", "Param3"), "calc3": ("ln56", "Param5"), "calc4": ("ln12", "Param1")}


class LostSkillCalcs(unittest.TestCase):
    def test_the_cells_d2r_reads_are_filled(self):
        data_tables.need(self)
        missiles = {r["Missile"].lower(): r for r in data_tables.rows("missiles")}
        seen = set()
        for r in data_tables.rows("skills"):
            for column in ("srvmissile", "srvmissilea", "srvmissileb", "srvmissilec"):
                m = missiles.get(r[column].lower())
                for cell in (HIT.get(m["pSrvHitFunc"], ()) + DAMAGE.get(m["pSrvDmgFunc"], ())) if m else ():
                    formula, base = FROM[cell]
                    if r[base]:  # Korlic's Leap Attack is D2R's own row: no stun
                        self.assertEqual(r[cell], formula, (r["skill"], cell))
                        seen.add(r["skill"])
        self.assertEqual(seen, {"Howl", "Howl Monster", "Shock Wave", "Shock Wave Boss", "FingermageBossShockWave"})


if __name__ == "__main__":
    unittest.main()
