"""#3688: D2R's collision map has sizes 0 to 3; creating a missile with a larger Size asserts (Collisn.cpp:1411)."""
import unittest

import data_tables

NUM_COLLISION_SIZES = 4  # the assertion is nSize < NUM_COLLISION_SIZES


class MissileCollisionSize(unittest.TestCase):
    def test_every_size_is_one_the_engine_accepts(self):
        data_tables.need(self)
        sizes = {r["Missile"]: int(r["Size"] or 0) for r in data_tables.rows("missiles")}
        self.assertIn("rabiesplague", sizes)
        self.assertEqual({name: size for name, size in sizes.items() if not 0 <= size < NUM_COLLISION_SIZES}, {})


if __name__ == "__main__":
    unittest.main()
