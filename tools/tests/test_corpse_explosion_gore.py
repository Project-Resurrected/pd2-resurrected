"""#3766: client function 11 never frees the gore of Corpse Explosion; D2R's 69 does when CltParam1's frames are over."""
import unittest

import data_tables


class CorpseExplosionGore(unittest.TestCase):
    def test_the_gore_has_a_timeout(self):
        data_tables.need(self)
        row = next(r for r in data_tables.rows("missiles") if r["Missile"] == "corpseexplosion")
        self.assertEqual((row["pCltDoFunc"], row["CltParam1"]), ("69", "750"))


if __name__ == "__main__":
    unittest.main()
