"""Shoreline masks and packed joins with synthetic floors and no game files."""
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
try:
    import numpy as np
    import native_shore as shore
    import native_water
except (ImportError, ValueError) as e:
    raise unittest.SkipTest(f"shore masks need numpy, scipy and the toolkit: {e}")


def floor():
    art = np.zeros((80, 160, 4), np.uint8)
    art[shore.liquid.DIAMOND] = (8, 4, 4, 255)
    art[-1] = 0  # the atlas supplies 79 rows
    return SimpleNamespace(name="sample", keys=[(0, 9, 0, 1), (0, 20, 0, 0)],
                           tiles=[art, np.zeros_like(art)])


def paint(key, tile):
    return shore.connected((tile[..., :3] == (8, 4, 4)).all(2)) if key[1] == 9 else np.zeros(tile.shape[:2], bool)


def packed(pieces):
    """Projected XZ after packing. The entity height shift along the view ray cancels in projection."""
    obj, variant = shore.liquid.dm.Obj, shore.liquid.dm.Variant
    mesh = {"PrimaryVertexData": {"Vertices": variant(None, [obj(None)])},
            "PrimaryTopology": {"Indices16": [0], "Groups": [{}]},
            "ExtendedData": variant(None, {"ReflectivePlanes": [{}]}), "BoneBindings": [{}]}
    native_water._sheet(mesh, np.zeros(2), pieces)
    return shore.liquid.geometry(mesh)[1]


class ShoreTests(unittest.TestCase):
    @patch.object(shore.Ds1, "read")
    def test_ds1_orders_installed_variants_skipping_hidden_and_blank(self, read):
        read.return_value.floors.return_value = np.array([
            [[9 << 20, 11 << 20, 30 << 20, 1 << 31 | 9 << 20]],
            [[20 << 20, 0, 0, 0]],
        ], dtype=np.uint32)
        f = floor()
        f.preset = {"entities": [{"name": "mxc_0", "components": [{"position": {"y": 0.03}}]}]}
        f.chunks = [dict(entity="mxc_0", cell=np.zeros((2, 2), int), key=np.array([1, 0]),
                         pos=np.array([[[0, 0], [10, 0], [0, 10]]] * 2))]
        self.assertEqual(shore.stacks(f, {(11, 0)}), {(0, 0): ((0, 0.03), (1, 0.03))})
        with self.assertRaisesRegex(ValueError, "different floor"):
            shore.stacks(f, candidate=lambda key: False)
        f.keys[1] = (0, 9, 0, 2)
        read.return_value.floors.return_value[1, 0, 0] = 9 << 20
        with self.assertRaisesRegex(ValueError, "ambiguous"):
            shore.stacks(f, {(11, 0)})
        self.assertEqual(shore.stacks(f, {(11, 0)}, candidate=lambda key: False), {})

    def test_bridge_island_and_alpha_hole_clip_the_lower_sheet(self):
        f = floor()
        f.tiles[1][:, 72:88] = (50, 30, 20, 255)
        f.tiles[1][33:47, 106:124] = (8, 4, 4, 255)
        f.tiles[0][33:47, 36:54, 3] = 0
        blocks, wet = shore.surface(f, {(0, 0): ((0, 0), (1, 0.03))}, paint)
        self.assertEqual(set(blocks), {(0, 0, 0)})
        tris, = blocks[0, 0, 0]
        seen = shore.liquid.covered(tris * shore.FINE, shore.FINE)
        self.assertFalse(seen.diagonal().any())
        self.assertFalse(seen[18, 46] or seen[46, 18])
        self.assertTrue(seen[8, 55] and wet[0, 3])

    def test_projected_join_closes_a_real_gap_after_independent_short_rounding(self):
        for axis in (0, 1):
            # Include a distant tile in the second mesh so its vertex scale differs.
            cells = {(5, 5): ((0, 0),)}
            for i in (6, 63):
                cells[(i, 5) if axis == 0 else (5, i)] = ((0, 0.03),)
            blocks, _ = shore.surface(floor(), cells, paint)
            first, second = blocks[0, 0, 0], blocks[0, 0, 0.03]
            edge = packed(second)[:, axis].min()
            self.assertLess(packed(first[:1])[:, axis].max(), edge)
            self.assertGreaterEqual(packed(first)[:, axis].max(), edge)

    def test_only_the_exposed_edge_overlaps_across_bands(self):
        f = floor()
        f.tiles[1][:, 72:88] = (50, 30, 20, 255)
        stack = ((0, 0), (1, 0.03))
        single, _ = shore.surface(f, {(5, 5): stack}, paint)
        cells = {(5, 5): stack, (6, 5): ((0, 0.03),), (5, 6): ((0, 0.03),)}
        blocks, _ = shore.surface(f, cells, paint)
        base, right, bottom = blocks[0, 0, 0]
        np.testing.assert_array_equal(base, single[0, 0, 0][0])
        for axis, strip in enumerate((right, bottom)):
            self.assertTrue(all(shore.liquid.area(t) < 0 for t in strip))
            self.assertAlmostEqual(strip[..., axis].max(), 6 + 64 / 32767)
            self.assertLess(strip[..., 1 - axis].max(), 6)

    @patch.object(native_water, "emit", autospec=True)
    def test_block_boundary_stays_exact_and_flow_keeps_the_open_tip(self, emit):
        cells = {(63, 5): ((0, 0),), (64, 5): ((0, 0.03),), (65, 5): ((1, 0),)}
        shore.emit("sample", None, None, Path("unused"), lambda *_: (floor(), cells),
                   lambda name, key, tile: paint(key, tile), namespace="sample", foam=0.04)
        _, blocks, wet, _ = emit.call_args.args
        self.assertEqual(emit.call_args.kwargs, {"namespace": "sample", "foam": 0.04})
        self.assertEqual(set(blocks), {(0, 0, 0), (1, 0, 0.03)})
        self.assertEqual(int(wet.sum()), 2 * shore.liquid.T ** 2)
        for (bx, _, _), (tris,) in blocks.items():
            self.assertEqual(sum(shore.liquid.area(t) for t in tris), -1)
            self.assertEqual(set(tris[..., 0].ravel()), {63 + bx, 64 + bx})
