"""#4151: a missile that bursts into a ring draws as many missiles as the server makes.

srvhit 5 and clthit 4 make one missile on every sHitPar1-th (cHitPar1-th) of 64 directions. The server sends none of them to the
clients, so a client sees only the ones it makes itself.
"""
import unittest

import data_tables


class HitRings(unittest.TestCase):
    def test_a_hit_ring_is_drawn_whole(self):
        data_tables.need(self)
        rings = [r for r in data_tables.rows("missiles") if r["pSrvHitFunc"] == "5" and r["pCltHitFunc"] == "4"]
        self.assertTrue({"IskatuMagicOrb", "voidbolt"} <= {r["Missile"] for r in rings})
        for row in rings:
            self.assertEqual(row["cHitPar1"] or "0", row["sHitPar1"] or "0", row["Missile"])
            self.assertEqual(row["CltHitSubMissile1"].lower(), row["HitSubMissile1"].lower(), row["Missile"])


if __name__ == "__main__":
    unittest.main()
