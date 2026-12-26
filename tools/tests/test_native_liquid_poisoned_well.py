"""Poisoned Well water geometry and the native liquid adapter. No game files required."""
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import native_liquid_poisoned_well as well


class Adapter(unittest.TestCase):
    def test_only_the_three_poisoned_well_exports(self):
        self.assertEqual(well.MAPS, ("poisonedwell", "poisonedwellv2", "poisonedwellv3"))
        ctx = SimpleNamespace(out=Path("one-layout"), run=Mock())
        surface = ctx.out / "surface"
        self.assertEqual(well.build(ctx), [surface])
        ctx.run.assert_called_once_with("native_liquid_poisoned_well.py", "--out", surface)


class Geometry(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        global np, Image
        try:
            import numpy as np
            from PIL import Image
            import native_lava  # noqa: F401
        except (ImportError, ValueError) as exc:
            raise unittest.SkipTest(str(exc))

    def test_high_sequence_water_under_a_bridge_on_a_different_page(self):
        with tempfile.TemporaryDirectory() as folder:
            pool, bank = Path(folder) / "pool.png", Path(folder) / "bank.png"
            Image.new("RGBA", (160, 80), (56, 92, 36, 255)).save(pool)
            # One shared brown/green pixel on a plank does not turn it into water.
            plank = Image.new("RGBA", (160, 80))
            plank.paste((50, 30, 20, 255), (0, 0, 80, 80))
            plank.putpixel((50, 40), (56, 92, 36, 255))
            plank.save(bank)
            rect = dict(atlas_xy=(0, 0), sprite_rect=(0, 0, 160, 80))
            a = {(0, 20, 1, 0): rect, (0, 60, 193, 0): rect}
            b = {(0, 60, 1, 0): rect, (0, 59, 100, 0): rect}
            pages = [("a", pool, (160, 80), a, 0, [0], dict.fromkeys(a, 0)),
                     ("b", bank, (160, 80), b, 1, [0], dict.fromkeys(b, 0))]
            water = (60 << 20) | (193 << 8) | 1
            bridge = (59 << 20) | (100 << 8) | 1
            floors = np.array([[[water, water | (1 << 31)]], [[bridge, 0]]], dtype=np.uint32)
            with patch.object(well, "pages", return_value=pages), patch.object(well, "floors", return_value=floors):
                wet, _ = well.painted("test", Path(folder))
            self.assertFalse(wet[:, well.GRID:].any())
            self.assertTrue(np.array_equal(wet[:, :well.GRID], np.triu(np.ones((well.GRID, well.GRID), bool))))

    def test_uv_from_an_unrelated_page_does_not_fit(self):
        layers = np.array([[[20 << 20 | 1 << 8 | 1]]])
        self.assertTrue(well.matches(layers, {(20, 1): (20, 10)}, 0.5, 0.5, 100, 50))
        self.assertFalse(well.matches(layers, {(20, 1): (20, 60)}, 0.5, 0.5, 100, 50))

    def test_bands_and_partial_last_chunk_cover_the_mask_once(self):
        bands = np.arange(17)[None, :] % 3
        wet = np.ones((well.GRID, 17 * well.GRID), bool)
        wet[5:27, 18:49] = False
        result = np.zeros_like(wet, int)
        for i, j, band, block in well.blocks(wet, bands):
            pts, tris = well.surface(block)
            for pair in pts[tris].reshape(-1, 6, 2):
                x, z = pair.min(0) + [i * well.GRID, j * well.GRID]
                r, b = pair.max(0) + [i * well.GRID, j * well.GRID]
                self.assertEqual(bands[0, x // well.GRID], band)
                result[z:b, x:r] += 1
        np.testing.assert_array_equal(wet, result)


if __name__ == "__main__":
    unittest.main()
