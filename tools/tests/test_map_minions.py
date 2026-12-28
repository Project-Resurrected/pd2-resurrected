"""#3811: the followers a map monster brings are map monsters too, not the campaign monster its row was copied from."""
import unittest

import data_tables


class MapMinions(unittest.TestCase):
    def test_no_map_monster_brings_campaign_monsters(self):
        data_tables.need(self)
        rows = {r["Id"]: r for r in data_tables.rows("monstats")}
        leaders = 0
        for i, r in rows.items():
            if not r["TreasureClass(H)"].startswith("Map "):
                continue
            for col in ("minion1", "minion2"):
                if r[col]:
                    leaders += 1
                    # eggs and boss adds have no treasure class at all
                    drops = rows[r[col]]["TreasureClass(H)"]
                    self.assertTrue(drops == "" or drops.startswith("Map "), f"{i} {col} {r[col]}: {drops}")
        self.assertGreater(leaders, 40)


if __name__ == "__main__":
    unittest.main()
