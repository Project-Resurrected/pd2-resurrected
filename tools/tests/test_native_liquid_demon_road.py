"""Demon Road's native lava (#3647). No installed map or game required."""
import csv
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))
import native_liquid_demon_road as road  # noqa: E402


class DemonRoad(unittest.TestCase):
    def test_all_and_only_demon_road_layouts(self):
        with (TOOLS.parent / "files/data/global/excel/lvlprest.txt").open(encoding="utf-8-sig") as f:
            row = next(r for r in csv.DictReader(f, delimiter="\t") if r["Name"] == "Demon Road Map")
        self.assertEqual(tuple(row[f"File{i + 1}"] for i in range(int(row["Files"]))),
                         tuple(f"pd2r25d/{m}.ds1" for m in road.MAPS))

    def test_dress_uses_this_layouts_surface_tiles_and_entity_limit(self):
        out, tiles = Path("demonroad2"), Path("tiles")
        run = mock.Mock()
        fragments = road.build(SimpleNamespace(out=out, run=run, tiles=tiles, max_entities=5300))
        surface, dress = fragments
        self.assertEqual((surface.parent, dress.parent), (out, out))
        self.assertEqual(run.call_args_list, [
            mock.call("native_liquid_demon_road.py", "--out", surface),
            mock.call("native_lava_dress.py", "--surface", surface, "--tiles", tiles, "--budget", 5300, "--out", dress),
        ])

    def test_bridge_slot_survives_terrain_seam_closing(self):
        try:
            import numpy as np
            import native_lava
            from assetkit.view.mapview import dt1
            from scipy import ndimage
        except (ImportError, ValueError) as e:
            self.skipTest(str(e))

        tiles = dt1.parse((TOOLS.parent / "files/data/global/tiles/PD2assets/borq.dt1").read_bytes())
        image, x, y = next(t for t in tiles if t.key == (0, 16, 22)).image()
        rate = road.SHORE_SAMPLES
        self.assertEqual(rate % (2 * native_lava.T), 0)
        rows, cols = native_lava.tile_pixels(rate)
        art = np.zeros_like(native_lava.DIAMOND)
        h, w = image.shape
        art[y:y + h, x:x + w] = image != 0
        plank = art[rows, cols]
        # The last rows face a solid landing. A slot over two texels wide survives the terrain pass.
        land = np.pad(plank, 4, constant_values=True)
        closed = ndimage.binary_closing(land, np.ones((3, 3)))
        self.assertTrue((~closed[rate + 3, 4:-4]).any())

    def test_fit_rejects_shifted_lava_and_unchecked_pages(self):
        try:
            import numpy as np
            import native_lava
            from assetkit.view.mapview.ds1 import Ds1
        except (ImportError, ValueError) as e:
            self.skipTest(str(e))

        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(native_lava, "Floor") as floor:
            root = Path(tmp)
            for name in road.MAPS:
                ds = Ds1.read(TOOLS.parent / f"files/data/global/tiles/pd2r25d/{name}.ds1")
                base, bridge = ds.floors()
                mask = ((base >> 20) & 63) == 20
                self.assertTrue((mask & (((bridge >> 20) & 63) == 16)).any())
                cells = np.argwhere(mask.T)
                floor.return_value.lava_cells.return_value = cells
                self.assertTrue(road.fits(name, root, root))
                floor.return_value.lava_cells.return_value = cells + [1, 0]
                self.assertFalse(road.fits(name, root, root))
                floor.return_value.lava_cells.return_value = cells
                (root / f"{name}_x1_floor_atlas.json").touch()
                self.assertFalse(road.fits(name, root, root))
