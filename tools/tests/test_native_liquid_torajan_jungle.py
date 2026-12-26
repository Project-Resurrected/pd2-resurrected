"""Offline checks for Torajan Jungle's native water, with synthetic floor art."""
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import native_liquid_torajan_jungle as jungle

try:
    import numpy as np
    import native_lava as liquid
    from assetkit.view.mapview.ds1 import Ds1
except (ImportError, ValueError) as e:
    raise unittest.SkipTest(f"river geometry needs numpy, scipy and the toolkit: {e}")


def tile():
    rgba = np.zeros((80, 160, 4), dtype=np.uint8)
    rgba[liquid.DIAMOND] = (8, 4, 4, 255)
    rgba[-1] = 0  # bottom tip outside the 79-pixel export
    return rgba


class TorajanTests(unittest.TestCase):
    def test_open_water_has_no_holes_but_shadows_are_dry(self):
        self.assertTrue(jungle.water(tile()).all())
        dry = np.zeros_like(tile())
        dry[33:36, 70:73] = (8, 4, 4, 255)
        dry[50:65, 60:85] = (8, 4, 4, 0)
        self.assertFalse(jungle.water(dry).any())

    def test_bridge_and_root_island_survive_triangulation(self):
        art = tile()
        art[:, 74:86] = (50, 30, 20, 255)
        art[35:45, 105:120] = (25, 20, 5, 255)
        mask = jungle.water(art)
        tris = liquid.outline_tris(mask, mask)
        seen = liquid.covered(tris, jungle.FINE)
        self.assertFalse(seen.diagonal().any())
        self.assertFalse(seen[19, 45])
        self.assertTrue(seen[45, 19])

    @patch.object(jungle, "surface_tiles", return_value={(63, 3): 0, (64, 3): 1, (65, 3): 2, (64, 4): 0})
    def test_masks_follow_floor_bands_across_chunk_boundary(self, _tiles):
        entities = [{"name": f"mxc_{i}", "components": [{"position": {"y": y}}]}
                    for i, y in enumerate((0, 0.03))]
        floor = SimpleNamespace(preset={"entities": entities}, tiles=[tile(), tile(), np.zeros_like(tile())],
                                chunks=[{"entity": "mxc_0", "key": [0, 2]}, {"entity": "mxc_1", "key": [1]}])
        blocks, wet = jungle.river(floor)
        self.assertEqual(set(blocks), {(0, 0, 0), (1, 0, 0.03), (1, 0, 0)})
        self.assertEqual(wet.sum(), 3 * liquid.T ** 2)
        self.assertTrue(wet[3 * liquid.T:4 * liquid.T, 63 * liquid.T:65 * liquid.T].all())
        self.assertEqual(blocks[0, 0, 0][0][..., 0].max(), 64)  # next block starts at zero
        middle = blocks[1, 0, 0.03][0]
        self.assertEqual(middle[..., 0].max(), 65)  # dry neighbour
        self.assertGreaterEqual(middle[..., 1].max() - 4, 0.00195)  # cover the next band's rounding
        for pieces in blocks.values():
            self.assertTrue(all(liquid.area(t) < 0 for t in pieces[0]))

    @patch.object(Ds1, "read")
    def test_upper_floor_wins_and_mismatched_exports_fail(self, read):
        read.return_value.floors.return_value = np.array([[[10 << 20]], [[14 << 20]]])
        floor = SimpleNamespace(name="jungle1", keys=[(0, 14, 0, 0), (0, 10, 0, 0)], ground={(0, 0): (0, 1)})
        self.assertEqual(jungle.surface_tiles(floor), {(0, 0): 0})
        floor.keys[0] = (0, 14, 2, 0)
        with self.assertRaisesRegex(ValueError, "different floor"):
            jungle.surface_tiles(floor)
        floor.ground.clear()
        with self.assertRaisesRegex(ValueError, "coverage"):
            jungle.surface_tiles(floor)
