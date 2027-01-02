"""#4090: an item saves a stat as value + `Save Add` in `Save Bits` bits. D2R's item writer (95032 0x37f592) clamps that
number unsigned, so a value below -`Save Add` is not cut to the lowest one: it is saved as the highest."""
import unittest

import data_tables

ROLLED = {"1", "2", "3", "8"}  # property functions that put min..max straight into the stat
SUBTRACTS = {"uber-difficulty"}  # -2 lowers the count the item already has


class CubeModSaveRange(unittest.TestCase):
    def test_no_recipe_gives_a_stat_less_than_it_can_save(self):
        data_tables.need(self)
        stats = {r["Stat"]: r for r in data_tables.rows("itemstatcost")}
        props = {r["code"]: r for r in data_tables.rows("properties")}
        bad, seen = [], 0
        for row in data_tables.rows("cubemain"):
            for mod in (f"{out}mod {n}" for out in ("", "b ", "c ") for n in range(1, 6)):
                low = min(int(row[f"{mod} min"] or 0), int(row[f"{mod} max"] or 0)) if row[mod] else 0
                if row["enabled"] != "1" or low >= 0 or row[mod] in SUBTRACTS:
                    continue
                prop = props[row[mod]]
                for n in range(1, 8):
                    stat = stats.get(prop[f"stat{n}"])
                    if stat and prop[f"func{n}"] in ROLLED and stat["Save Bits"]:
                        seen += 1
                        if low + int(stat["Save Add"] or 0) < 0:
                            bad.append((row["description"], row["input 1"], stat["Stat"], low))
        self.assertGreater(seen, 0)
        self.assertEqual(bad, [])


if __name__ == "__main__":
    unittest.main()
