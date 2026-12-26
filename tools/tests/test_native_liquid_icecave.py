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
    def test_only_icecave_water_and_all_five_layouts(self):
        self.assertEqual(maps.modules()["icecave"].MAPS, (
            "frozenriver1", "frozenriver2", "frozenriver3", "tombsofkanemith", "zharice"))
        for style in (5, 6, 50, 60):
            self.assertFalse(ice.paint("zharice", (0, style, 1, 0), tile()).any())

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
