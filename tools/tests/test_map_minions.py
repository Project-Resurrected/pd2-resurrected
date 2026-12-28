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

    def test_swamp_leaders_bring_swamp_followers(self):
        """#3978: Rathma's second area has its own copy of each monster (`*Rat2`), with its own treasure class."""
        data_tables.need(self)
        rows = {r["Id"]: r for r in data_tables.rows("monstats")}
        swamp = {i for i in rows if i.endswith("Rat2")}
        self.assertEqual({rows[i]["TreasureClass(H)"] for i in swamp}, {"Map Void2"})
        brought = {i: rows[i]["minion1"] for i in swamp if rows[i]["minion1"]}
        self.assertEqual(brought, {"overseerRat2": "minion5Rat2", "unraveler3Rat2": "skeleton4Rat2"})


if __name__ == "__main__":
    unittest.main()
