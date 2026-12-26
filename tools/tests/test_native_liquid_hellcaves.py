"""The two Warlord of Blood floors and their rock cutouts (#3651). No installed game required."""
import csv
import json
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock, patch

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))
import native_liquid_hellcaves as caves  # noqa: E402


class Hellcaves(unittest.TestCase):
    def test_only_both_warlord_layouts_and_one_surface_fragment(self):
        with (TOOLS.parent / "files/data/global/excel/lvlprest.txt").open(encoding="utf-8-sig") as f:
            layouts = {r["LevelId"]: r["File1"] for r in csv.DictReader(f, delimiter="\t") if r["LevelId"] in ("202", "203")}
        self.assertEqual(layouts, {"202": "pd2r25d/hellcaves.ds1", "203": "pd2r25d/hellcavefortress.ds1"})
        self.assertEqual(caves.MAPS, tuple(Path(layouts[k]).stem for k in ("202", "203")))
        context = SimpleNamespace(run=Mock(), out=Path("out"))
        self.assertEqual(caves.build(context), [context.out / "surface"])
        context.run.assert_called_once_with("native_liquid_hellcaves.py", "--out", context.out / "surface")


class Geometry(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        global np, lava, Ds1, dt1
        try:
            import numpy as np
            import native_lava as lava
            from assetkit.view.mapview import dt1
            from assetkit.view.mapview.ds1 import Ds1
        except (ImportError, ValueError) as e:
            raise unittest.SkipTest(str(e))

    def test_fit_checks_both_layers_and_boundary_cells(self):
        for name, count, edge, open_count in (("hellcaves", 1056, 72, 463), ("hellcavefortress", 219, 39, 61)):
            ds = Ds1.read(caves.TILES / f"{name}.ds1")
            base, upper = ds.floors()
            cells = np.argwhere((base.T >> 20 & 63) == 20)
            x, z = cells.T
            self.assertEqual(len(cells), count)
            self.assertEqual(((x == 0) | (z == 0) | (x == ds.width - 1) | (z == ds.height - 1)).sum(), edge)
            ground = {(i, j): (8 + int(upper[j, i] >> 8 & 63),) for i, j in cells if upper[j, i]}
            self.assertEqual(len(cells) - len(ground), open_count)
            keys = [(0, 20, n, 0) for n in range(8)] + [(0, 48, n, 0) for n in range(64)]
            chunk = dict(lava=np.ones(count, bool), cell=cells, key=base[z, x] >> 8 & 63)
            floor = SimpleNamespace(keys=keys, chunks=[chunk], ground=ground, lava_cells=Mock(return_value=cells))
            self.assertTrue(caves.matches(floor, base, upper))
            floor.lava_cells.return_value = cells[1:]  # lose the corner at (0, 0)
            self.assertFalse(caves.matches(floor, base, upper))
            floor.lava_cells.return_value = cells
            chunk["key"][0] ^= 1
            self.assertFalse(caves.matches(floor, base, upper))
            chunk["key"][0] ^= 1
            ground.pop(next(iter(ground)))
            self.assertFalse(caves.matches(floor, base, upper))

    def test_solid_rock_keeps_its_underlay_and_cutouts_let_lava_through(self):
        rocks = dt1.parse((caves.TILES.parent / "PD2assets/hellcaves_base.dt1").read_bytes())
        tiles = {}
        for seq in (30, 33):
            image, x, y = next(t for t in rocks if t.key == (0, 48, seq)).image()
            tile = tiles[seq] = np.zeros((*lava.DIAMOND.shape, 4), np.uint8)
            tile[y:y + len(image), x:x + image.shape[1], 3] = (image > 0) * 255
        cells = np.array([(0, 0), (1, 0), (2, 0)]).repeat(2, axis=0)
        chunk = dict(cell=cells, lava=np.ones(6, bool), pos=(cells[:, None, :] + 0.5) * lava.CELL)

        def init(floor):
            floor.ground, floor.tiles, floor.chunks = {(0, 0): (30,), (1, 0): (33,)}, tiles, [chunk]
            floor.cut = {}

        with patch.object(lava.Floor, "__init__", init):
            floor = caves.cave_floor(lava)()
        self.assertEqual(floor.lava_cells().tolist(), [[1, 0], [2, 0]])
        mask = floor.land()[:lava.T]
        self.assertTrue(mask[:, :lava.T].all())
        partial = mask[:, lava.T:2 * lava.T]
        self.assertTrue(partial.any() and not partial.all())
        self.assertFalse(mask[:, 2 * lava.T:3 * lava.T].any())
        self.assertTrue(mask[:, 3 * lava.T:].all())  # no current in the void

    def test_surface_sits_above_lower_walls_and_below_the_overhang(self):
        floor = Mock()
        floor.lava_cells.return_value = [(87, 29)]
        stock = {"entities": [{"components": [{"filename": lava.STOCK}]}], "dependencies": {"textures": []}}
        read = {lava.STOCK_PRESET: json.dumps(stock), lava.lod0(lava.STOCK): b"model"}.__getitem__

        def fitted(_floor, cells, like, model, out, frag, drop, settings):
            self.assertEqual(drop, 0)
            frag["add"].append({"components": [{"position": {"y": 0}}]})

        with (tempfile.TemporaryDirectory() as tmp, patch.object(lava, "PRIVATE", lava.PRIVATE),
              patch.object(caves, "cave_floor", return_value=Mock(return_value=floor)),
              patch.object(lava, "land_only", return_value=1), patch.object(lava, "stock", return_value=read),
              patch.object(lava, "tree_of", return_value=(None, {"Textures": []})), patch.object(lava, "fitted", fitted)):
            root = Path(tmp)
            caves.surface("hellcaves", root, root, root)
            frag = json.loads((root / "frag.json").read_bytes())
        floor.trim.assert_not_called()
        self.assertNotIn("terrain", frag)
        height = frag["add"][0]["components"][0]["position"]["y"]
        self.assertGreater(height, lava.st.LOWER_TOP)
        self.assertLess(height, 0.04884)  # measured bottom of the upper floor in both layouts
