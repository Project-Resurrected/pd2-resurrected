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


def packed_triangles(pieces, origin=(0, 0), *, with_uv=False):
    """Projected XZ after packing. The entity height shift along the view ray cancels in projection."""
    obj, variant = shore.liquid.dm.Obj, shore.liquid.dm.Variant
    mesh = {"PrimaryVertexData": {"Vertices": variant(None, [obj(None)])},
            "PrimaryTopology": {"Indices16": [0], "Groups": [{}]},
            "ExtendedData": variant(None, {"ReflectivePlanes": [{}]}), "BoneBindings": [{}]}
    packed = []
    for sheet in native_water._sheets(mesh, np.asarray(origin), pieces):
        _, pos, uv, tris = shore.liquid.geometry(sheet)
        cells = pos / shore.liquid.CELL + origin
        packed.append(np.column_stack((cells, uv))[tris] if with_uv else cells[tris])
    return np.concatenate(packed)


def covered(blocks, points):
    """Test projected cell coordinates against actual indexed, upward-facing triangles."""
    tris = np.concatenate([packed_triangles(batch) for batch in blocks.values()])
    edges = np.roll(tris, -1, axis=1) - tris
    delta = np.asarray(points)[:, None, None, :] - tris
    side = edges[..., 0] * delta[..., 1] - edges[..., 1] * delta[..., 0]
    return (side <= 1e-12).all(axis=2).any(axis=1)


def strips(stops):
    return np.array([t for a, b in zip(stops, stops[1:]) for t in (
        [(0, a), (0, b), (64, b)], [(0, a), (64, b), (64, a)])], float)


class ShoreTests(unittest.TestCase):
    def test_displaced_join_shares_every_packed_segment_only_where_selected(self):
        # One long edge faces three segments, including a one-sample sliver.
        coarse, fine = strips([0, 64]), strips([0, 1, 43, 64])
        cells = {(x, 0): ((0, 0),) if x % 2 == 0 else ((0, 0), (1, 0.03)) for x in (0, 1, 4, 5)}

        def build(selected):
            with patch.object(shore.liquid, "outline_tris", side_effect=[coarse[:, ::-1], fine[:, ::-1]]):
                blocks, wet = shore.surface(floor(), cells, paint, conform_cells=selected)
            return blocks[0, 0, 0], wet

        def segments(tris):
            edges = np.stack([tris, np.roll(tris, -1, axis=1)], axis=2).reshape(-1, 2, 2)
            seam = edges[np.isclose(edges[:, :, 0], 1, atol=.001).all(axis=1)]
            return sorted(map(tuple, np.sort(seam[:, :, 1], axis=1)))

        def wave(tris):
            a, b = next(pair for pair in segments(tris) if pair[0] < .5 < pair[1])
            return np.interp(.5, [a, b], [a ** 2, b ** 2])

        plain, flow = build(())
        np.testing.assert_array_equal(plain[0], coarse / 64)
        packed = packed_triangles(plain)
        self.assertGreater(wave(packed[:2]) - wave(packed[2:8]), .1)
        for selected in ({(0, 0)}, {(1, 0)}):
            pieces, wet = build(selected)
            np.testing.assert_array_equal(wet, flow)
            for i in (1, 2, 3):
                np.testing.assert_array_equal(pieces[i], plain[i])
            self.assertEqual(len(pieces[0]), 4)
            packed = packed_triangles(pieces)
            self.assertEqual(segments(packed[:4]), segments(packed[4:10]))
            self.assertEqual(wave(packed[:4]), wave(packed[4:10]))

    def test_displaced_join_rejects_only_incompatible_selected_seams(self):
        stack = ((0, 0),)
        cells = {(62, 0): stack, (63, 0): stack, (64, 0): stack}
        with patch.object(shore.liquid, "outline_tris", return_value=strips([0, 1, 43, 64])[:, ::-1]):
            plain, flow = shore.surface(floor(), cells, paint)
            interior, wet = shore.surface(floor(), cells, paint, conform_cells={(62, 0)})
            np.testing.assert_array_equal(flow, wet)
            for key in plain:
                np.testing.assert_array_equal(plain[key], interior[key])
            # Same subdivisions, but the small block's scale puts the 43/64 endpoint elsewhere.
            left = packed_triangles(plain[0, 0, 0]).reshape(-1, 2)
            right = packed_triangles(plain[1, 0, 0], (64, 0)).reshape(-1, 2)
            self.assertAlmostEqual(np.unique(left[left[:, 0] >= 64, 1])[2], .672029, places=6)
            self.assertAlmostEqual(np.unique(right[right[:, 0] == 64, 1])[2], .671888, places=6)
            for cell in ((63, 0), (64, 0)):
                with self.assertRaisesRegex(ValueError, r"packed water join .*63, 0.*64, 0.*segment"):
                    shore.surface(floor(), cells, paint, conform_cells={cell})
            shore.surface(floor(), {**cells, (64, 0): ((0, 0.03),)}, paint, conform_cells={(63, 0)})

    def test_displaced_join_ignores_empty_batches_when_measuring_block_scale(self):
        full, empty = ((0, 0),), ((0, 0), (1, 0.03))
        cells = {(65, 0): empty, (63, 0): full, (64, 0): full, (126, 0): empty}

        def build(layout, selected):
            outlines = [np.empty((0, 3, 2)), strips([0, 1, 43, 64])[:, ::-1]]
            with patch.object(shore.liquid, "outline_tris", side_effect=outlines):
                return shore.surface(floor(), layout, paint, conform_cells=selected)

        # The last populated piece sets the scale even with an empty first batch.
        compatible = {**cells, (127, 0): full}
        plain, flow = build(compatible, ())
        blocks, wet = build(compatible, {(63, 0)})
        np.testing.assert_array_equal(wet, flow)
        self.assertEqual([len(p) for p in blocks[1, 0, 0]], [0, 6, 0, 6])
        for key, origin in (((0, 0, 0), (0, 0)), ((1, 0, 0), (64, 0))):
            np.testing.assert_array_equal(packed_triangles(blocks[key], origin, with_uv=True),
                                          packed_triangles(plain[key], origin, with_uv=True))
        with self.assertRaisesRegex(ValueError, "incompatible packed water join"):
            build(cells, {(63, 0)})

    def test_displaced_join_allows_compatible_partial_block(self):
        # The last piece stops just short of the far edge but rounds to the same shader scale.
        full = strips([0, 64])
        short = full * (0.99999, 1)
        cells = {(63, 0): ((0, 0),), (64, 0): ((0, 0),), (127, 0): ((0, 0), (1, 0.03))}
        with patch.object(shore.liquid, "outline_tris", side_effect=[full[:, ::-1], short[:, ::-1]]):
            blocks, _ = shore.surface(floor(), cells, paint, conform_cells={(63, 0)})
        self.assertLess(np.max(blocks[1, 0, 0]), 128)
        a = packed_triangles(blocks[0, 0, 0])
        b = packed_triangles(blocks[1, 0, 0], (64, 0))
        np.testing.assert_array_equal(np.unique(a[..., 1]), np.unique(b[..., 1]))

    def test_displaced_join_across_blocks_keeps_overlap_under_uv_waves(self):
        # Match the second stair's X=128 and Z=64 seams, using real pack/decode arithmetic.
        for axis, near, far, extent in ((0, (127, 59), (128, 59), (128, 63)),
                                        (1, (126, 63), (126, 64), (127, 64))):
            coarse, fine = strips([0, 64]), strips([0, 1, 43, 64])
            outlines = [t[:, ::-1] if axis == 0 else t[:, :, ::-1] for t in (coarse, fine)]
            cells = {near: ((0, 0),), far: ((0, 0), (1, 0.03)), extent: ((0, 0),)}
            with patch.object(shore.liquid, "outline_tris", side_effect=outlines):
                blocks, _ = shore.surface(floor(), cells, paint, conform_cells={far})

            def seam(cell):
                bx, bz = (i // 64 for i in cell)
                tris = packed_triangles(blocks[bx, bz, 0], (64 * bx, 64 * bz), with_uv=True)
                edges = np.stack([tris, np.roll(tris, -1, axis=1)], axis=2).reshape(-1, 2, 4)
                hits = edges[(abs(edges[:, :, axis] - far[axis]) < .002).all(axis=1)]
                hits = hits[hits[:, :, 1 - axis].min(axis=1) < far[1 - axis] + 1]
                reverse = hits[:, 0, 1 - axis] > hits[:, 1, 1 - axis]
                hits[reverse] = hits[reverse, ::-1]
                return hits[hits[:, 0, 1 - axis].argsort()]

            a, b = seam(near), seam(far)
            self.assertEqual(len(a), 3)
            np.testing.assert_array_equal(a[:, :, 1 - axis], b[:, :, 1 - axis])
            np.testing.assert_array_equal(a[:, :, 2:], b[:, :, 2:])

            def wave(points, phase):
                # Project displaced vertices, then interpolate as the triangle rasterizer does.
                uv = points[:, :, 2:]
                shift = .02 * np.sin(phase + 1024 * uv[:, :, 1 - axis])
                moved = points[:, :, :2] + shift[:, :, None]
                return np.linspace(moved[:, 0], moved[:, 1], 9)

            for phase in np.linspace(0, 2 * np.pi, 17):
                left, right = wave(a, phase), wave(b, phase)
                np.testing.assert_array_equal(left[:, :, 1 - axis], right[:, :, 1 - axis])
                self.assertTrue((left[:, :, axis] > right[:, :, axis]).all())

    def test_precise_diagonal_shares_the_packed_middle_vertex(self):
        # A--B is opposite A--M and M--B. M rounds off the long edge at
        # this block's scale, even though the unpacked points are collinear.
        a, m, b, c, d = (20, 21), (21, 22), (22, 23), (25, 29), (22, 21)
        tris = np.array([[c, b, a], [a, m, d], [m, b, d]], float)
        origin = np.array([59, 38])
        stack = ((0, 0), (1, 0.03))
        with patch.object(shore.liquid, "outline_tris", return_value=tris[:, ::-1]):
            plain, _ = shore.surface(floor(), {tuple(origin): stack}, paint)
            precise, _ = shore.surface(floor(), {tuple(origin): stack}, paint, precise_stacks={stack})
        np.testing.assert_array_equal(plain[0, 0, 0][0], origin + tris / shore.FINE)
        for blocks in (plain, precise):
            blocks[0, 0, 0].append(np.array([[[61, 45], [61, 45.25], [61.375, 45.25]]]))
        samples = origin + np.array([[20.5, 21.5], [21.5, 22.5], [20.5, 23.5]]) / shore.FINE
        self.assertFalse(covered(plain, samples).any())
        np.testing.assert_array_equal(covered(precise, samples), [True, True, False])

    def test_precise_cutout_only_limits_the_selected_stack(self):
        f = floor()
        f.tiles[1][:, 70:90] = (90, 80, 70, 255)
        open_water = ((0, 0),)
        cutout = ((0, 0), (1, 0.03))
        cells = {(0, 0): open_water, (1, 0): cutout}
        with patch.object(shore.liquid, "outline_tris", wraps=shore.liquid.outline_tris) as outline:
            _, before = shore.surface(f, cells, paint)
            _, after = shore.surface(f, cells, paint, precise_stacks={cutout})
            self.assertEqual([call.args[2] for call in outline.call_args_list], [0.75, 0.75, 0.75, 0.25])
        np.testing.assert_array_equal(before, after)

    def test_precise_opening_preserves_dry_samples_and_neighbour_geometry(self):
        f = floor()
        f.tiles[1][..., 3] = 255
        f.tiles[1][35:45, 75:85, 3] = 0
        # Identical art on two different upper layers. Only the first opts in.
        cutout = ((0, 0), (1, 0.03))
        cells = {(0, 0): cutout, (1, 0): ((0, 0), (1, 0.06))}
        before, _ = shore.surface(f, cells, paint)
        after, _ = shore.surface(f, cells, paint, precise_stacks={cutout})
        original, neighbour = before[0, 0, 0]
        precise, untouched = after[0, 0, 0]
        np.testing.assert_array_equal(neighbour, untouched)
        opening = f.tiles[1][shore.SAMPLES][..., 3] < 128
        self.assertTrue((shore.liquid.covered(original * shore.FINE, shore.FINE) & ~opening).any())
        np.testing.assert_array_equal(shore.liquid.covered(precise * shore.FINE, shore.FINE), opening)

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

    def stacked_floor(self):
        # Descent v4 (98, 63). Reverse the face order so UV order alone cannot pass.
        f = floor()
        f.keys = [(0, 2, 24, 1), (0, 2, 24, 2)]
        f.preset = {"entities": [{"name": "mxc_0", "components": [{"position": {"y": 0.03}}]}]}
        vertices = [{"Position": [0, y, 0, 0]} for y in [10] * 4 + [8] * 4]
        indices = [0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7]
        mesh = {"PrimaryVertexData": {"Vertices": SimpleNamespace(obj=vertices)},
                "PrimaryTopology": {"Indices16": indices},
                "ExtendedData": SimpleNamespace(obj={"VertexScale": 160.04})}
        pos = np.array([[0, 0], [0, 10], [10, 10], [10, 0]] * 2, float)
        pos[:4] += 0.01 * shore.liquid.st.VIEW_XZ_PER_Y
        step = 160.04 / 32767
        pos = np.rint(pos / step) * step
        f.chunks = [dict(entity="mxc_0", cell=np.zeros((4, 2), int), key=np.array([1, 1, 0, 0]),
                         tree={"Meshes": [mesh]}, pos=pos[indices].reshape(4, 3, 2))]
        return f, vertices, indices

    @patch.object(shore.Ds1, "read")
    def test_duplicate_key_needs_two_complete_quads_at_distinct_layer_lifts(self, read):
        read.return_value.floors.return_value = np.full((2, 1, 1), 0x2018C2)
        f, vertices, indices = self.stacked_floor()
        self.assertEqual(shore.stacks(f), {(0, 0): ((0, 0.03), (1, 0.03))})
        for bad in ([8] * 4, [10, 10, 10, 9]):
            for v, y in zip(vertices[:4], bad):
                v["Position"][1] = y
            with self.assertRaisesRegex(ValueError, "ambiguous"):
                shore.stacks(f)
        for v in vertices[:4]:
            v["Position"][1] = 10
        with patch.dict(f.chunks[0], key=np.array([0, 1, 0, 1])):
            with self.assertRaisesRegex(ValueError, "ambiguous"):
                shore.stacks(f)
        indices[5] = 1
        with self.assertRaisesRegex(ValueError, "ambiguous"):
            shore.stacks(f)
        indices[5] = 3
        read.return_value.floors.return_value[1, 0, 0] = 0
        with self.assertRaisesRegex(ValueError, "ambiguous"):
            shore.stacks(f)

    @patch.object(shore.Ds1, "read")
    def test_same_variant_still_requires_both_layers(self, read):
        read.return_value.floors.return_value = np.full((2, 1, 1), 0x2018C2)
        f, vertices, _ = self.stacked_floor()
        chunk, = f.chunks
        chunk["key"][:] = 0
        self.assertEqual(shore.stacks(f), {(0, 0): ((0, 0.03), (0, 0.03))})
        with patch.dict(chunk, {k: chunk[k][2:] for k in ("key", "cell", "pos")}):
            with self.assertRaisesRegex(ValueError, "ambiguous"):
                shore.stacks(f)
        for v in vertices[:4]:
            v["Position"][1] = 8
        with self.assertRaisesRegex(ValueError, "ambiguous"):
            shore.stacks(f)

    @patch.object(shore.Ds1, "read")
    def test_reject_overlapping_faces_and_short_floor_edges(self, read):
        read.return_value.floors.return_value = np.full((2, 1, 1), 0x2018C2)
        f, _, indices = self.stacked_floor()
        pos = f.chunks[0]["pos"]
        indices[4] = 1  # shared outside edge (0, 1) instead of diagonal (0, 2)
        pos[1, 1] = pos[0, 1]
        with self.assertRaisesRegex(ValueError, "ambiguous"):
            shore.stacks(f)
        indices[4] = 2
        pos[1, 1] = pos[0, 2]
        pos[:2, :, 0] *= 0.99
        with self.assertRaisesRegex(ValueError, "ambiguous"):
            shore.stacks(f)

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
            edge = packed_triangles(second)[..., axis].min()
            self.assertLess(packed_triangles(first[:1])[..., axis].max(), edge)
            self.assertGreaterEqual(packed_triangles(first)[..., axis].max(), edge)

    def test_packed_four_cell_corner_laps_only_a_wet_diagonal(self):
        cells = {(5, 5): ((0, 0),), (6, 5): ((0, 0.03),), (5, 6): ((0, 0.03),),
                 (6, 6): ((0, 0.03),), (63, 5): ((0, 0.03),)}
        blocks, _ = shore.surface(floor(), cells, paint)
        samples = (5.999, 6.0001, 6.0007, 6.0013, 6.002)
        self.assertTrue(covered(blocks, [(x, z) for x in samples for z in samples]).all())
        del cells[6, 6]
        blocks, _ = shore.surface(floor(), cells, paint)
        self.assertFalse(covered(blocks, [(6.0007, 6.0007), (6.1, 6.1)]).any())

    def test_packed_internal_wet_boundary_preserves_both_bands_and_dry_cutouts(self):
        cells = {(5, 5): ((0, 0), (1, 0.03)), (63, 5): ((0, 0.03),)}
        for axis in (0, 1):
            f = floor()
            f.keys[1] = (0, 9, 1, 0)
            y, x = np.indices((80, 160))
            right = (y + 0.5) / 80 + (1 if axis == 0 else -1) * ((x + 0.5) / 160 - 0.5) >= 0.5
            f.tiles[1][right] = f.tiles[0][right]
            blocks, wet = shore.surface(f, cells, paint)
            self.assertEqual(set(blocks), {(0, 0, 0), (0, 0, 0.03)})
            self.assertEqual(wet.sum(), 2 * shore.liquid.T ** 2)
            samples = [(5.5007, z) if axis == 0 else (z, 5.5007) for z in np.linspace(5.05, 5.95, 19)]
            self.assertTrue(covered(blocks, samples).all())
            # Continue the upper band beyond the cell, across the end of the slit.
            neighbour = (5, 6) if axis == 0 else (6, 5)
            joined, _ = shore.surface(f, {**cells, neighbour: ((0, 0.03),)}, paint)
            end = (5.5007, 6.0007) if axis == 0 else (6.0007, 5.5007)
            self.assertTrue(covered(joined, [end]).all())
            f.tiles[1][30:50, 60:100] = (60, 52, 32, 255)
            blocks, _ = shore.surface(f, cells, paint)
            self.assertFalse(covered(blocks, [(5.5007, 5.5007)]).any())
            self.assertTrue(covered(blocks, [samples[0], samples[-1]]).all())

    def test_packed_corner_inside_a_stacked_cell(self):
        f = floor()
        f.keys[1] = (0, 9, 1, 0)
        y, x = np.indices((80, 160))
        outer = (y + 0.5) / 80 + abs((x + 0.5) / 160 - 0.5) >= 0.5
        f.tiles[1][outer] = f.tiles[0][outer]
        cells = {(5, 5): ((0, 0), (1, 0.03)), (63, 5): ((0, 0.03),)}
        blocks, _ = shore.surface(f, cells, paint)
        self.assertTrue(covered(blocks, [(5.5007, 5.5007)]).all())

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
