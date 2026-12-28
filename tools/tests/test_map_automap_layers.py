"""#3933: the game keeps the explored map per levels.txt Layer, by tile position, so two maps on one Layer must not overlap.

Two levels that Vis links are halves of one map, joined at an edge, and stay on one Layer (Hellcaves and Hellcave Fortress)."""
import unittest
from itertools import combinations

import data_tables

LAYERS = 100  # the buckets of D2R's explored map file (.ma0 to .ma3)
MAPS = range(170, 232)  # PD2's maps and uber levels


def area(row):
    """A level's tiles (left, top, right, bottom) at its largest difficulty. Its DS1 has one tile more than Size."""
    x, y = int(row["OffsetX"]), int(row["OffsetY"])
    width, height = (max(int(row[size + mode]) for mode in ("", "(N)", "(H)")) + 1 for size in ("SizeX", "SizeY"))
    return x, y, x + width, y + height


def linked(a, b):
    return b["Id"] in [a[f"Vis{i}"] for i in range(8)]


def overlap(a, b):
    return a[0] < b[2] and b[0] < a[2] and a[1] < b[3] and b[1] < a[3]


class MapAutomapLayers(unittest.TestCase):
    def test_maps_on_one_layer_do_not_overlap(self):
        data_tables.need(self)
        # -1 in OffsetX: the game places the level next to another one, never where the maps are
        levels = [r for r in data_tables.rows("levels") if r["Id"] and r["Layer"] and int(r["OffsetX"] or -1) >= 0]
        self.assertEqual({int(r["Id"]) for r in levels} & set(MAPS), set(MAPS))
        for a, b in combinations(levels, 2):
            if (int(a["Id"]) in MAPS or int(b["Id"]) in MAPS) and overlap(area(a), area(b)):
                self.assertEqual(a["Layer"] == b["Layer"], linked(a, b), f"{a['Name']} and {b['Name']}, Layer {a['Layer']}")

    def test_layers_fit_the_explored_map_file(self):
        data_tables.need(self)
        for row in data_tables.rows("levels"):
            if row["Layer"]:
                self.assertLess(int(row["Layer"]), LAYERS, row["Name"])


if __name__ == "__main__":
    unittest.main()
