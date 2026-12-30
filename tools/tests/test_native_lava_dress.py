"""The lava shore dresser's rules on made-up cells: no game data."""
import random
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import native_lava_dress as D  # noqa: E402
from native_lava_common import Cells  # noqa: E402


def light(name: str, x: float, *more) -> dict:
    return {"name": name, "components": [{"type": "TransformDefinitionComponent", "position": {"x": x, "y": 0, "z": 55}},
                                         {"type": "PointLightDefinitionComponent", "radius": 20}, *more]}


class NativeLavaDress(unittest.TestCase):
    def test_only_bare_lights_out_of_reach_of_land_go(self):
        land = np.zeros((11, 20), bool)
        land[:, :5] = True
        cells = SimpleNamespace(land=land, wall=np.zeros_like(land))
        preset = {"entities": [light("near", 75), light("far", 95), light("fire", 95, {"type": "VfxDefinitionComponent"})]}
        self.assertEqual(D.idle_lights(cells, preset), ["far"])
        cells.wall[5, 9] = True
        self.assertEqual(D.idle_lights(cells, preset), [])

    def test_scatter_keeps_its_count_and_gap(self):
        got = D.scatter(random.Random(1), np.argwhere(np.ones((30, 30))) * 1., 5, 8)
        self.assertEqual(len(got), 5)
        self.assertTrue(all(np.hypot(a[0] - b[0], a[1] - b[1]) >= 8 for i, a in enumerate(got) for b in got[:i]))

    def test_a_whole_map_has_a_bare_pad_and_its_edge_cells(self):
        land = np.zeros((12, 14), bool)
        cells = SimpleNamespace(land=land, wall=land, walkable=lambda x, y: np.full((5, 5), (x, y) == (13, 0)))
        floor = SimpleNamespace(land=lambda n: np.zeros((256 * n, 256 * n), bool),
                                lava_cells=lambda: np.array([(13, 1), (0, 11)]))
        g = D.ground(cells, floor, (0, 0, 14, 12))
        self.assertEqual({v.shape for v in g.values()}, {((12 + 2 * D.PAD) * D.N, (14 + 2 * D.PAD) * D.N)})

        def at(key):
            return {(int(x), int(z)) for z, x in np.argwhere(g[key]) // D.N - D.PAD}

        self.assertEqual(at("walk"), {(13, 0)})
        self.assertEqual(at("lava"), {(13, 1)})           # (0, 11) is off every player's screen

    def test_walkable_follows_the_dt1_blocks(self):     # native_lava_common.py
        cells = Cells.__new__(Cells)
        tile = 1 << 20 | 2 << 8
        cells.floors, cells.walls, cells.orient = [np.array([[0, tile]])], [np.array([[0, 0]])], [np.array([[0, 0]])]
        cells.blocks = {(0, 1, 2): 1 << (4 - 0) * 5 + 3}      # sub-tile x 3, y 0
        self.assertFalse(cells.walkable(0, 0).any())          # no floor
        self.assertEqual(np.argwhere(~cells.walkable(1, 0)).tolist(), [[0, 3]])

    def test_the_screen_reaches_farther_along_the_grid_than_across_it(self):
        walk = np.zeros((41, 41), bool)
        walk[20, 20] = True
        got = D.on_screen(walk)
        self.assertTrue(got[20, 29] and got[24, 24])
        self.assertFalse(got[20, 30] or got[25, 25])

    def test_the_budget_thins_glows_and_lights_harder_and_never_adds(self):
        full = {"soft": 4000, "splash": 3000}
        self.assertEqual(D.thinning(full, 7000), 1)
        k = D.thinning(full, 2500)
        self.assertGreater(k, 1)
        self.assertAlmostEqual(4000 / k ** 2 + 3000 / k, 2500)
        with self.assertRaises(SystemExit):
            D.thinning(full, 0)


if __name__ == "__main__":
    unittest.main()
