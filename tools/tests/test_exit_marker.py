"""#4092: plugin/core-rules/skill/exit_marker.cpp skips D2R's assertion for an exit without a lvlwarp.txt row, so every exit
levels.txt does name must have its row (the assertion can no longer report a missing one)."""
import unittest

import data_tables


class ExitMarker(unittest.TestCase):
    def test_every_named_exit_has_its_lvlwarp_row(self):
        data_tables.need(self)
        warps = {row["Id"] for row in data_tables.rows("lvlwarp")}
        levels = [row for row in data_tables.rows("levels") if row["Name"] != "Expansion"]
        exits = {(row["Name"], i): row[f"Warp{i}"] for row in levels for i in range(8)}
        self.assertEqual(exits["Necropolis Jungle", 0], "-1")  # Rathma's first level: four markers of this exit
        self.assertEqual({key: warp for key, warp in exits.items() if warp not in warps | {"", "-1"}}, {})


if __name__ == "__main__":
    unittest.main()
