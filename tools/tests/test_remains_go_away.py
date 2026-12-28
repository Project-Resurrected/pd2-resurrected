"""#3950: client function 11 never frees a missile; D2R's 70 does once its animation is over and its owner is gone."""
import unittest

import data_tables


class RemainsGoAway(unittest.TestCase):
    def test_vine_and_sacrifice_remains_are_freed(self):
        data_tables.need(self)
        rows = {r["Missile"]: r["pCltDoFunc"] for r in data_tables.rows("missiles")}
        for name in ("vine beast death", "sacrificecorpseexplosion"):
            self.assertEqual(rows[name], "70", name)


if __name__ == "__main__":
    unittest.main()
