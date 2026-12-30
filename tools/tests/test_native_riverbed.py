"""Synthetic checks for the shared cobble-bed and pond masks."""
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
try:
    import numpy as np
    import native_riverbed as river
    import native_shore as shore
except (ImportError, ValueError) as e:
    raise unittest.SkipTest(f"river masks need numpy, scipy and the toolkit: {e}")


class RiverbedTests(unittest.TestCase):
    def test_mixed_bank_keeps_wood_grass_boulders_and_transparent_holes(self):
        tile = np.full((80, 160, 4), (12, 12, 12, 255), np.uint8)
        tile[:, :40] = (48, 40, 32, 255)
        tile[25:28, 20:23] = (4, 4, 4, 255)
        tile[30:50, 60:80] = (24, 36, 12, 255)
        tile[20:40, 90:110] = (72, 72, 72, 255)
        tile[50:55, 115:123, 3] = 0
        mask = river.paint("bank", tile)
        self.assertFalse(mask[:, :40].any())
        self.assertFalse(mask[40, 70] or mask[30, 100] or mask[52, 120])
        self.assertTrue(mask[40, 50])
        self.assertFalse(river.paint(None, tile).any())

    def test_brown_pond_is_distinct_from_neutral_cobbles(self):
        tile = np.full((80, 160, 4), (28, 32, 16, 255), np.uint8)
        tile[24:56, 50:100] = (12, 12, 8, 255)
        self.assertTrue(river.paint("pond", tile)[40, 75])
        self.assertFalse(river.paint("pond", tile)[40, 35])
        self.assertFalse(river.paint("bank", tile).any())

    def test_fill_checks_every_variant_and_requires_the_anchor(self):
        art = np.full((80, 160, 4), (8, 8, 8, 255), np.uint8)
        floor = SimpleNamespace(keys=[(0, 2, 24, 0), (0, 2, 24, 1)], tiles=[art, art.copy()])
        with patch.object(shore, "layout", return_value=(floor, {})):
            args = ("sample", None, None, lambda *_: "fill")
            river.layout(*args, [(2, 24)])
            floor.tiles[1][..., :3] = (28, 32, 16)
            with self.assertRaisesRegex(ValueError, "different river bed"):
                river.layout(*args, [(2, 24)])
            with self.assertRaisesRegex(ValueError, "missing river fill"):
                river.layout(*args, [(40, 1)])
