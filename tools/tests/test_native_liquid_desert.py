"""Synthetic canal crossings, oasis banks and dry floor stacks."""
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import native_liquid_desert as desert

try:
    import numpy as np
    import native_shore as shore
except (ImportError, ValueError) as e:
    raise unittest.SkipTest(f"shore masks need numpy, scipy and the toolkit: {e}")


def tile(colour):
    rgba = np.zeros((80, 160, 4), np.uint8)
    rgba[shore.liquid.DIAMOND] = (*colour, 255)
    rgba[-1] = 0
    return rgba


class DesertWaterTests(unittest.TestCase):
    @patch.object(shore, "emit", autospec=True)
    def test_only_caldeum_water_sits_between_packed_floor_and_mist(self, emit):
        # The referenced upper floor vertices and fog quads use steps 10 and 11.
        step = 160.03514 / 32767
        for name in desert.MAPS:
            with self.subTest(name=name):
                desert.generate(name, None, None, Path("unused"))
                options = emit.call_args.kwargs
                if name in ("caldeum", "caldeum2", "caldeum3"):
                    self.assertIn("lift", options)
                    y = 0.04 + options["lift"]
                    self.assertGreater(y - 10 * step, 0.0024)
                    self.assertGreater(11 * step - y, 0.0024)
                    self.assertEqual(options["shallow_rgba"], (0.32, 0.38, 0.20, 0))
                    self.assertEqual(options["transmission"], 1)
                    self.assertEqual(options["normal_intensity"], 4)
                else:
                    self.assertEqual(options, {"namespace": "desert", "ease": 1.0})

    def test_scope_and_only_market_gets_more_room(self):
        self.assertCountEqual(desert.MAPS, (
            "caldeum", "caldeum2", "caldeum3", "market2", "ruinedcistern", "ruinedcisternv2",
            "ruinedcisternv3", "darktemple", "darktemplev2", "darktemplev3", "djinnsdomain", "djinnsdomainred"))
        self.assertEqual(desert.ENTITY_LIMITS, {"market2": 6200})

    def test_quay_and_oasis_share_an_id_but_not_a_palette(self):
        key = (0, 39, 3, 0)
        for name, expected, other in (("caldeum3", desert.CANAL, desert.OASIS),
                                      ("market2", desert.OASIS, desert.CANAL)):
            self.assertTrue(desert.paint(name, key, tile(expected)).any())
            self.assertFalse(desert.paint(name, key, tile(other)).any())
        self.assertTrue(desert.paint("market2", (0, 7, 24, 0), tile(desert.CANAL)).any())

    def test_decks_palace_paving_blood_and_walkable_cistern_stay_dry(self):
        for name, style, seq, colour in (
            ("caldeum", 39, 13, desert.CANAL), ("caldeum2", 40, 59, desert.CANAL),
            ("darktemplev3", 10, 20, desert.CANAL), ("ruinedcistern", 52, 13, desert.OASIS),
            ("djinnsdomain", 40, 16, desert.OASIS), ("djinnsdomainred", 42, 12, desert.OASIS),
        ):
            self.assertFalse(desert.paint(name, (0, style, seq, 0), tile(colour)).any(), name)
        self.assertIn((42, 16), desert.blank("djinnsdomainred"))
        self.assertNotIn((42, 12), desert.blank("djinnsdomainred"))

    def test_canal_glints_only_join_the_sheet_on_open_water(self):
        art = tile(desert.CANAL)
        art[30:50, 70:90, :3] = (40, 36, 28)
        floor = SimpleNamespace(keys=[(0, 8, 24, 0)], tiles=[art])
        blocks, _ = shore.surface(floor, {(0, 0): ((0, 0),)}, lambda k, a: desert.paint("market2", k, a))
        triangles, = blocks[0, 0, 0]
        self.assertEqual(len(triangles), 2)
        self.assertFalse(desert.paint("market2", (0, 8, 23, 0), art)[40, 80])
        art[40, 80, 3] = 0
        self.assertFalse(desert.paint("market2", (0, 8, 24, 0), art)[40, 80])

    def test_planted_pond_keeps_reeds_and_sand(self):
        art = tile(desert.OASIS)
        art[:, :60, :3] = (124, 104, 64)
        art[32:48, 94:112, :3] = (28, 24, 8)
        floor = SimpleNamespace(keys=[(0, 39, 22, 0)], tiles=[art])
        blocks, _ = shore.surface(floor, {(0, 0): ((0, 0),)},
                                  lambda k, a: desert.paint("djinnsdomainred", k, a), ease=1.0)
        triangles, = blocks[0, 0, 0]
        seen = shore.liquid.covered(triangles * shore.FINE, shore.FINE)
        self.assertFalse(seen[23, 41])
        self.assertFalse(seen[50, 10])
        self.assertTrue(seen[32, 32])

    @patch.object(shore.Ds1, "read")
    def test_duplicate_paving_variants_safe_only_outside_water_stacks(self, read):
        read.return_value.floors.return_value = np.array([[[1]], [[1]]])
        chunk = dict(entity="mxc_0", cell=np.zeros((2, 2), int), key=np.array([0, 1]),
                     pos=np.array([[[0, 0], [10, 0], [0, 10]]] * 2))
        entity = {"name": "mxc_0", "components": [{"position": {"y": 0}}]}
        floor = SimpleNamespace(name="market2", chunks=[chunk], preset={"entities": [entity]},
                                keys=[(0, 0, 0, 1), (0, 0, 0, 0)])
        self.assertEqual(shore.stacks(floor, candidate=lambda k: desert.colour("market2", k)), {})
        with self.assertRaisesRegex(ValueError, "ambiguous"):
            shore.stacks(floor)
        floor.keys[0] = (0, 0, 1, 0)
        with self.assertRaisesRegex(ValueError, "different floor"):
            shore.stacks(floor, candidate=lambda k: False)

    @patch.object(shore, "stacks", return_value={})
    @patch.object(shore.liquid, "Floor")
    def test_market_fit_checks_both_pigments(self, floor, stacks):
        floor.return_value.keys = [(0, 8, 24, 0), (0, 39, 50, 0)]
        floor.return_value.tiles = [tile(desert.CANAL), tile(desert.OASIS)]
        self.assertTrue(desert.fits("market2", None, Path("unused")))
        for i in (0, 1):
            with patch.object(floor.return_value, "tiles", floor.return_value.tiles.copy()) as tiles:
                tiles[i] = tile((40, 36, 28))
                with self.assertRaisesRegex(ValueError, "water paint"):
                    desert.fits("market2", None, Path("unused"))
