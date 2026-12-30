"""Ice cave donor selection, shelf edges and exposed water."""
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import native_lava_maps as maps
import native_liquid_icecave as ice

try:
    import numpy as np
    import native_shore as shore
    import native_water
except (ImportError, ValueError) as e:
    raise unittest.SkipTest(f"ice masks need numpy, scipy and the toolkit: {e}")


def tile():
    art = np.zeros((80, 160, 4), np.uint8)
    art[shore.liquid.DIAMOND] = (*ice.TEAL, 255)
    art[-1] = 0
    return art


class IceCaveTests(unittest.TestCase):
    @patch.object(ice, "layout")
    @patch.object(native_water, "emit")
    def test_only_zhar_stairs_and_adjoining_water_match_wave_vertices(self, emit, layout):
        floor = SimpleNamespace(keys=[(0, 50, 1, 0), (0, 7, 0, 0)], tiles=[tile(), tile()])
        stairs = {(58, 38), (126, 62)}
        banks = {(58, 39), (126, 63), (59, 38), (125, 62)}
        cells = {cell: ((int(cell not in stairs), 0),) for cell in stairs | banks | {(58, 40), (80, 30)}}
        layout.return_value = floor, cells
        with patch.object(shore, "surface", wraps=shore.surface) as surface:
            ice.generate("zharice", None, None, Path("unused"))
            self.assertEqual(surface.call_args.kwargs["conform_cells"], stairs | banks)
            ice.generate("frozenriver1", None, None, Path("unused"))
            self.assertFalse(surface.call_args.kwargs["conform_cells"])

    def test_only_icecave_water_and_all_five_layouts(self):
        self.assertEqual(maps.modules()["icecave"].MAPS, (
            "frozenriver1", "frozenriver2", "frozenriver3", "tombsofkanemith", "zharice"))
        for style, seq in ((5, 1), (6, 1), (50, 2), (50, 15), (60, 1)):
            self.assertFalse(ice.paint("zharice", (0, style, seq, 0), tile()).any())

    @patch.object(shore, "layout")
    @patch.object(native_water, "emit", autospec=True)
    def test_zhar_water_copy_is_visible_only_through_stair_cutouts(self, emit, layout):
        keys = [(0, 7, 0, i) for i in range(3)] + [(0, 50, 1, 0), (0, 30, 4, 0)]
        floor = SimpleNamespace(keys=keys, tiles=[tile() for _ in keys])
        # The opaque upper stair must hide even identically coloured water below.
        floor.tiles[4][:, :74, 3] = 0
        layout.return_value = floor, {(0, 0): ((3, 0), (4, 0.03)), (1, 0): ((0, 0),)}
        with patch.object(shore.liquid, "outline_tris", wraps=shore.liquid.outline_tris) as outline:
            ice.generate("zharice", None, None, Path("unused"))
            self.assertEqual([call.args[2] for call in outline.call_args_list], [0.25, 0.75])
        candidate = layout.call_args.kwargs["candidate"]
        self.assertTrue(candidate((50, 1)))
        self.assertFalse(candidate((50, 15)))
        _, blocks, wet, _ = emit.call_args.args
        self.assertEqual(set(blocks), {(0, 0, 0)})
        tris, _ = blocks[0, 0, 0]
        seen = shore.liquid.covered(tris * shore.FINE, shore.FINE)
        expected = floor.tiles[4][shore.SAMPLES][..., 3] < 128
        expected[-1, -1] = False  # the missing atlas tip is supported by the opaque stair
        np.testing.assert_array_equal(seen, expected)
        self.assertTrue(wet[3, 0])
        self.assertFalse(wet[0, 3])

        for name in set(ice.MAPS) - {"zharice"}:
            ice.layout(name, None, None)
            self.assertFalse(layout.call_args.kwargs["candidate"]((50, 1)))
            self.assertFalse(ice.paint(name, keys[3], floor.tiles[3]).any())
        floor.tiles[3][40, 80, :3] = 0
        with self.assertRaisesRegex(ValueError, "50.1"):
            ice.layout("zharice", None, None)

    def test_floes_shelves_and_planks_cut_holes_in_teal(self):
        art = tile()
        art[:, :60] = (132, 132, 132, 255)
        art[32:48, 96:114] = (52, 56, 60, 255)
        art[:, 74:86] = (56, 48, 40, 255)
        floor = SimpleNamespace(keys=[(0, 7, 37, 0)], tiles=[art])
        blocks, _ = shore.surface(floor, {(0, 0): ((0, 0),)}, lambda k, a: ice.paint("tombsofkanemith", k, a))
        tris, = blocks[0, 0, 0]
        seen = shore.liquid.covered(tris * shore.FINE, shore.FINE)
        self.assertFalse(seen[50, 10] or seen[22, 42] or seen.diagonal().any())
        self.assertTrue(seen[10, 50])

    def test_mixed_ice_threshold_is_in_source_pixels_only(self):
        art = tile()
        art[..., :3] = (52, 56, 60)
        art[30:46, 70:86, :3] = ice.TEAL
        for n in (4, 5, 6):
            self.assertEqual(ice.paint("frozenriver2", (0, 7, n, 0), art).sum(), 256)
        art[30, 70, :3] = 0
        self.assertFalse(ice.paint("frozenriver2", (0, 7, 4, 0), art).any())
        self.assertTrue(ice.paint("frozenriver2", (0, 7, 0, 0), art)[30, 70])
        art[30:46, 70:86, :3] = 0
        art[35:45, 75:85, :3] = ice.TEAL
        for n in (4, 5, 6):
            floor = SimpleNamespace(keys=[(0, 7, n, 0), (0, 7, 0, 0)], tiles=[art, tile()])
            masks, cells = ice.shelves("frozenriver2", floor, {(0, 0): ((0, 0),), (1, 0): ((1, 0),)})
            self.assertFalse(masks.keys[cells[0, 0][0][0]].any())

    def test_narrow_strips_require_the_matching_exposed_edge(self):
        bridge = tile()
        bridge[..., :3] = (56, 48, 40)
        bridge[14:26, 36:45] = (*ice.TEAL, 255)  # 108 pixels at the left edge
        bridge[53:67, 113:128] = (*ice.TEAL, 255)
        bridge[67, 115:119] = (*ice.TEAL, 255)  # 214 at the right
        floor = SimpleNamespace(keys=[(0, 7, 40, 0), (0, 7, 0, 0), (0, 5, 2, 0)],
                                tiles=[bridge, tile(), tile()])
        cells = {(2, 2): ((0, 0),), (1, 2): ((1, 0),), (3, 2): ((1, 0), (2, 0.03)),
                 (6, 2): ((0, 0),), (7, 2): ((1, 0),), (5, 2): ((2, 0),),
                 (9, 2): ((0, 0),), (9, 1): ((1, 0),)}
        masks, stacks = ice.shelves("frozenriver2", floor, cells)
        for x, expected in ((2, 108), (6, 214), (9, 0)):
            self.assertEqual(masks.keys[stacks[x, 2][0][0]].sum(), expected)

    @patch.object(native_water, "emit", autospec=True)
    def test_ice_donor_and_all_three_fill_variants(self, emit):
        floor = SimpleNamespace(keys=[(0, 7, 0, i) for i in range(3)], tiles=[tile() for _ in range(3)])
        floor.tiles[2][40, 80] = (52, 56, 60, 255)
        with patch.object(shore, "layout", return_value=(floor, {(1, 1): ((2, 0),)})):
            ice.generate("frozenriver1", None, None, Path("unused"))
            self.assertEqual(emit.call_args.kwargs, dict(namespace="icecave", preset=ice.PRESET, model=ice.MODEL,
                                                         flow_suffix="/riverice01_flow.texture"))
            self.assertEqual(int(emit.call_args.args[2].sum()), shore.liquid.T ** 2)
            floor.tiles[1][..., :3] = (52, 56, 60)
            with self.assertRaisesRegex(ValueError, "variant 1"):
                ice.fits("frozenriver1", None, None)
