"""Small synthetic shorelines, without game files or a water donor."""
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import native_liquid_waterways as waterways

try:
    import numpy as np
    import native_shore as shore
except (ImportError, ValueError) as e:
    raise unittest.SkipTest(f"shore masks need numpy, scipy and the toolkit: {e}")


def tile():
    rgba = np.zeros((80, 160, 4), np.uint8)
    rgba[shore.liquid.DIAMOND] = (8, 4, 4, 255)
    rgba[-1] = 0
    return rgba


def kurast(key, rgba):
    return waterways.paint("kurastopenwide", key, rgba)


class WaterwaysTests(unittest.TestCase):
    def test_only_the_eight_layouts_and_private_fragment(self):
        self.assertCountEqual(waterways.MAPS, ("kurastopenwide", "kurastopenwide2", "kurastopenwide3",
                              "zharkurast", "urehcity", "fallengardens", "necropolis_1", "necropolis_2"))
        context = SimpleNamespace(out=Path("here"), run=Mock())
        self.assertEqual(waterways.build(context), [context.out / "water"])
        context.run.assert_called_once_with("native_liquid_waterways.py", "--out", context.out / "water")

    def test_tile_family_and_alpha_exclude_boat_shadows_and_empty_ground(self):
        art = tile()
        self.assertFalse(kurast((0, 35, 7, 0), art).any())
        self.assertFalse(kurast((0, 2, 3, 0), art).any())
        self.assertTrue(waterways.paint("urehcity", (0, 2, 3, 0), art).any())
        self.assertTrue(waterways.paint("zharkurast", (0, 51, 0, 0), art).any())
        art[..., 3] = 0
        art[20:25, 70:76, 3] = 255
        art[35:55, 60:100] = (0, 0, 0, 255)
        self.assertFalse(waterways.paint("necropolis_2", (0, 10, 0, 0), art).any())

    @patch.object(shore.Ds1, "read")
    def test_visible_order_includes_style_20_but_ignores_hidden_and_blank(self, read):
        read.return_value.floors.return_value = np.array([
            [[(9 << 20) + 1, 11 << 20 | 37 << 8, 30 << 20, 1 << 31 | 9 << 20]],
            [[20 << 20, 0, 0, 0]],
        ], dtype=np.uint32)
        chunk = dict(entity="mxc_1", cell=np.zeros((2, 2), int), key=np.array([0, 1]),
                     pos=np.array([[[0, 0], [10, 0], [0, 10]]] * 2))
        entity = {"name": "mxc_1", "components": [{"position": {"y": 0.03}}]}
        floor = SimpleNamespace(name="fallengardens", chunks=[chunk], preset={"entities": [entity]},
                                keys=[(0, 20, 0, 1), (0, 9, 0, 0)])
        self.assertEqual(shore.stacks(floor, waterways.BLANK[floor.name]), {(0, 0): ((1, 0.03), (0, 0.03))})
        with self.assertRaisesRegex(ValueError, "different floor"):
            shore.stacks(floor)
        floor.keys[1] = (0, 9, 1, 0)
        with self.assertRaisesRegex(ValueError, "different floor"):
            shore.stacks(floor, waterways.BLANK[floor.name])

    def test_opaque_crossing_and_island_cut_the_lower_layer_but_gaps_show_water(self):
        bridge = np.zeros_like(tile())
        bridge[:, 73:87] = (64, 38, 18, 255)
        bridge[33:47, 106:124] = (8, 4, 4, 255)  # dry boat shadow
        floor = SimpleNamespace(tiles=[tile(), bridge], keys=[(0, 29, 12, 0), (0, 35, 4, 0)])
        blocks, flow = shore.surface(floor, {(0, 0): ((0, 0.0), (1, 0.03))}, kurast)
        self.assertEqual(set(blocks), {(0, 0, 0.0)})
        tris, = blocks[0, 0, 0.0]
        seen = shore.liquid.covered(tris * shore.FINE, shore.FINE)
        self.assertFalse(seen.diagonal().any())
        self.assertFalse(seen[18, 46])
        self.assertTrue(seen[46, 18])
        self.assertTrue(flow[3, 0])

    def test_garden_masonry_and_roots_survive_in_the_water_tile(self):
        art = tile()
        art[:, 74:86] = (56, 72, 72, 255)
        art[33:47, 106:124] = (36, 32, 20, 255)
        floor = SimpleNamespace(tiles=[art], keys=[(0, 9, 0, 0)])
        blocks, _ = shore.surface(floor, {(0, 0): ((0, 0),)},
                                  lambda k, a: waterways.paint("fallengardens", k, a), ease=1.0)
        tris, = blocks[0, 0, 0]
        seen = shore.liquid.covered(tris * shore.FINE, shore.FINE)
        self.assertFalse(seen.diagonal().any())
        self.assertFalse(seen[18, 46])
        self.assertTrue(seen[46, 18])

    def test_open_cells_meet_at_block_boundary_at_their_own_heights(self):
        floor = SimpleNamespace(tiles=[tile()], keys=[(0, 29, 12, 0)])
        cells = {(63, 5): ((0, 0),), (64, 5): ((0, 0.03),)}
        blocks, flow = shore.surface(floor, cells, kurast)
        self.assertEqual(set(blocks), {(0, 0, 0), (1, 0, 0.03)})
        self.assertEqual(flow.sum(), 2 * shore.liquid.T ** 2)
        for (bx, _, _), (tris,) in blocks.items():
            self.assertTrue(all(shore.liquid.area(t) < 0 for t in tris))
            self.assertEqual(sum(shore.liquid.area(t) for t in tris), -1)
            self.assertEqual(set(tris[..., 0].ravel()), {63 + bx, 64 + bx})

    def test_band_lap_follows_only_wet_edges_and_never_stretches_a_bridge(self):
        bridge = np.zeros_like(tile())
        bridge[:, 72:88] = (50, 30, 20, 255)
        floor = SimpleNamespace(tiles=[tile(), bridge], keys=[(0, 29, 12, 0), (0, 35, 4, 0)])
        stack = ((0, 0), (1, 0.03))
        single, _ = shore.surface(floor, {(5, 5): stack}, kurast)
        cells = {(5, 5): stack, (6, 5): ((0, 0.03),), (5, 6): ((0, 0.03),)}
        blocks, _ = shore.surface(floor, cells, kurast)
        base, right, bottom = blocks[0, 0, 0]
        np.testing.assert_array_equal(base, single[0, 0, 0][0])
        for axis, strip in enumerate((right, bottom)):
            self.assertTrue(all(shore.liquid.area(t) < 0 for t in strip))
            self.assertAlmostEqual(strip[..., axis].max(), 6 + 64 / 32767)
            self.assertLess(strip[..., 1 - axis].max(), 6)
        cells[6, 5] = ((1, 0.03),)
        cells[5, 6] = ((0, 0),)
        blocks, _ = shore.surface(floor, cells, kurast)
        self.assertEqual(len(blocks[0, 0, 0]), 2)  # dry edge and same band need no strips
