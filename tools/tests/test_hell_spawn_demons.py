"""#3765: every Hell Spawn a level places is a demon, so bonuses against demons work on it."""
import unittest

import data_tables


class HellSpawnDemons(unittest.TestCase):
    def test_placed_hell_spawns_are_demons(self):
        data_tables.need(self)
        rows = {r["Id"]: r for r in data_tables.rows("monstats") if r["NameStr"] in ("HellSpawn", "GreaterHellSpawn")}
        placed = {v for r in data_tables.rows("levels") for c, v in r.items() if c and c.rstrip("0123456789") in ("mon", "nmon", "umon")}
        used = placed & rows.keys()
        self.assertLessEqual({"minion10", "minion11"}, used)
        self.assertEqual({i for i in used if rows[i]["demon"] != "1"}, set())


if __name__ == "__main__":
    unittest.main()
