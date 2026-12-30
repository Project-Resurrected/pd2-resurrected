"""16-bit water boundaries with a synthetic donor and no map opt-in."""
import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from test_native_water import donor, liquid, np, overlay, water


class WaterSplitTests(unittest.TestCase):
    def test_exact_limit_keeps_original_vertices_and_topology(self):
        points = np.arange(65535 * 2).reshape(-1, 2)
        tris = np.arange(65535).reshape(-1, 3)
        (vertices, indices), = water._parts(points, tris)
        self.assertIs(vertices, points)
        self.assertIs(indices, tris)

    def test_one_extra_vertex_preserves_packed_edge_triangles_and_records(self):
        # 21,845 disjoint triangles, then the other half of the first square.
        # Its extent alone would give a very different position scale.
        i = np.arange(21845)
        base = 64.125 + np.stack([i % 255, i // 255], 1) / 4
        first = base[:, None] + np.array([[0, 0], [0, 1], [1, 1]]) / 8
        last = base[0] + np.array([[[0, 0], [1, 1], [1, 0]]]) / 8
        blocks = {(1, 1, 0.03): [np.concatenate([first, last])]}
        wet = np.zeros((water.SIDE, water.SIDE), bool)
        components = [{"type": "TransformDefinitionComponent"},
                      {"type": "ModelDefinitionComponent", "filename": water.RIVER}]
        files = {water.PRESET: json.dumps({"entities": [{"components": components}]}),
                 liquid.lod0(water.RIVER): b"donor"}
        saved = []

        def save(out, frag, path, source, gr2, tree):
            mesh, = tree["Meshes"]
            verts, pos, uv, tris = liquid.geometry(mesh)
            ext = mesh["ExtendedData"].obj
            self.assertLessEqual(len(verts), 65535)
            self.assertEqual(len(np.unique(tris)), len(verts))
            self.assertEqual(mesh["PrimaryTopology"]["Groups"][0]["TriCount"], len(tris))
            for end, bound in (("Min", np.min), ("Max", np.max)):
                box = ext["bb" + end]
                self.assertEqual(box, mesh["BoneBindings"][0]["OBB" + end])
                np.testing.assert_array_equal(box[::2], np.float32(bound(pos, axis=0)))
            corners = [verts[j]["Position"] for j in tris[0]]
            saved.append((uv[tris] * liquid.SPAN, corners, ext["VertexScale"]))
            self.assertNotIn(path, frag["models"])
            frag["models"][path] = source

        def flow(mask, path):
            self.assertIs(mask, wet)
            path.write_bytes(b"flow")

        tree = donor("data/hd/rive_flow.texture")
        with tempfile.TemporaryDirectory() as tmp, patch.object(liquid, "stock", return_value=files.__getitem__), \
                patch.object(liquid, "tree_of", return_value=(None, tree)), patch.object(liquid, "save", save):
            out = Path(tmp)
            water.emit("basin", blocks, wet, out, write_flow=flow)
            frag = json.loads((out / "frag.json").read_text("utf-8"))
        (a, edge_a, scale_a), (b, edge_b, scale_b) = saved
        np.testing.assert_array_equal(a, first)
        np.testing.assert_array_equal(b, last)
        self.assertEqual(scale_a, scale_b)
        self.assertEqual([edge_a[0], edge_a[2]], edge_b[:2])
        paths = ["data/hd/env/model/pd2r_water/basin/water_1_1_0_03" + s for s in (".model", "_part1.model")]
        self.assertEqual(frag["models"], dict.fromkeys(paths, water.RIVER))
        preset = {"terrain": {}, "entities": [], "dependencies": {k: [] for k in ("models", "textures", "particles", "physics")}}
        merged = overlay.merge_preset(preset, [frag])
        one, two = merged["entities"]
        self.assertEqual(one["components"][0]["position"], two["components"][0]["position"])
        self.assertEqual([d["path"] for d in merged["dependencies"]["models"]], paths)

    def test_small_sheet_keeps_original_packed_values(self):
        mesh, = donor(None)["Meshes"]
        tris = np.array([[[127, 2], [127, 3], [128, 3]], [[127, 2], [128, 3], [128, 2]]])
        sheet, = water._sheets(mesh, np.array([64, 0]), [tris[:1], tris[1:]])
        verts = sheet["PrimaryVertexData"]["Vertices"].obj
        # Packed values from the original single-sheet emitter.
        self.assertEqual([v["Position"] for v in verts], [
            [32249, 0, 1024, 23497], [32249, 0, 1536, 23497],
            [32761, 0, 1024, 23497], [32761, 0, 1536, 23497]])
        self.assertEqual([v["TextureCoordinates0"] for v in verts],
                         [[14320, 8192], [14320, 8704], [14336, 8192], [14336, 8704]])
        self.assertEqual(sheet["PrimaryTopology"]["Indices16"], [0, 1, 3, 0, 3, 2])
        self.assertEqual(sheet["ExtendedData"].obj["VertexScale"], 640.1270141601562)
