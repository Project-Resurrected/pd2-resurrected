"""Exercise native_water with a synthetic water donor and no game files."""
import copy
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
try:
    import numpy as np
    import native_water as water
    import native_lava as liquid
    import native_lava_overlay as overlay
except (ImportError, ValueError) as e:
    raise unittest.SkipTest(f"native water needs numpy, scipy and the toolkit: {e}")


def donor(flow):
    obj, variant = liquid.dm.Obj, liquid.dm.Variant
    constants = {"UseFlowTexture": int(flow is not None), "WaterFlowDirection": 0.25,
                 "WaterTransmissionDistanceMax": 1, "ShoreFoamDepth": 1}
    paths = ["data/hd/normal.texture"] + ([flow] if flow else [])
    maps = [obj(None, {"Map": obj(None, {"Texture": obj(None, {"FromFileName": p})})}) for p in paths]
    mat = obj(None, {"Maps": maps, "ExtendedData": variant(None, constants)})
    mesh = {"PrimaryVertexData": {"Vertices": variant(None, [obj(None)])},
            "PrimaryTopology": {"Indices16": [0], "Groups": [{}]},
            "ExtendedData": variant(None, {"ReflectivePlanes": [{}]}), "BoneBindings": [{}]}
    return obj(None, {"Materials": [mat], "Meshes": [mesh], "Textures": [{"FromFileName": "x.tga"} for _ in paths]})


ICE_PATHS = ["data/hd/env/texture/global/water/water_ocean01_NRM.texture",
             "data/hd/env/texture/global/water/water_ocean02_NRM.texture",
             "data/hd/env/texture/global/water/foam_ocean01_MSK.texture"]


def ice_donor(name="riverice01", biome=True):
    tree = donor(f"data/hd/env/texture/global/flow/expansion/icecave/{name}_FLOW.texture")
    mat, = tree["Materials"]
    mat["Name"] = f"{name}_water"
    mat["ExtendedData"].obj["technique"] = "WaterMaterial"
    normal, flow = mat["Maps"]
    mat["Maps"] = [normal, copy.deepcopy(normal), copy.deepcopy(normal), flow]
    for entry, usage, path in zip(mat["Maps"][:3], ("NormalTexture", "DetailNormalTexture", "FoamMaskTexture"), ICE_PATHS):
        entry["Usage"] = usage
        entry["Map"]["Texture"]["FromFileName"] = path
    flow["Usage"] = "WaterFlowTexture"
    tree["Textures"] = [{"FromFileName": "env/biome/expansion_icecave.biome"}] if biome else []
    return tree


class WaterTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.out = Path(tmp.name) / "fragment"
        self.wet = np.zeros((1024, 1024), bool)
        self.wet[8:12, 508:512] = True
        self.tris = np.array([[[127, 2], [127, 3], [128, 3]], [[127, 2], [128, 3], [128, 2]]])
        self.blocks = {(1, 0, 0): [self.tris[:1], self.tris[1:]]}
        self.saved = {}

    def emit(self, flow="data/hd/rive_flow.texture", tree=None, **options):
        model = options.get("model", water.RIVER)
        components = [{"type": "TransformDefinitionComponent"},
                      {"type": "ModelDefinitionComponent", "filename": model.upper()}, {"type": "PhysicsComponent"}]
        files = {options.get("preset", water.PRESET): json.dumps({"entities": [{"components": components}]}),
                 liquid.lod0(model): b"donor"}

        def save(out, frag, path, source, gr2, tree):
            self.saved[path] = copy.deepcopy(tree)
            liquid.write(out, path, b"sheet")
            frag["models"][path] = source

        with patch.object(liquid, "stock", return_value=files.__getitem__), \
                patch.object(liquid, "tree_of", return_value=(None, tree or donor(flow))) as parse, \
                patch.object(liquid, "save", save):
            water.emit("delta", self.blocks, self.wet, self.out, **options)
        parse.assert_called_once_with(b"donor")
        return json.loads((self.out / "frag.json").read_text("utf-8"))

    def test_one_current_across_blocks_and_floor_bands(self):
        self.blocks[1, 0, 0.03] = [self.tris[:1]]
        self.blocks[2, 0, 0] = [self.tris + (1, 0)]
        with patch.object(liquid, "flow", return_value=np.zeros((1024, 1024, 2), np.float32)) as flow:
            frag = self.emit(namespace="marsh")
        flow.assert_called_once()
        np.testing.assert_array_equal(flow.call_args.args[0], ~self.wet)
        texture = "data/hd/env/texture/pd2r_marsh/delta/river_flow.texture"
        fmt, w, h, levels = liquid.dt.parse_texture((self.out / texture).read_bytes())
        self.assertEqual((fmt, w, h, len(levels)), (57, 1024, 1024, 11))
        self.assertEqual(len(levels[0]), w * h // 2)
        self.assertEqual(frag["deps"]["textures"], ["data/hd/normal.texture", texture])
        self.assertEqual(frag["map"], "delta")
        self.assertEqual(len(frag["models"]), 3)
        preset = {"terrain": {}, "entities": [], "dependencies": {k: [] for k in ("models", "textures", "particles", "physics")}}
        packed = overlay.merge_preset(preset, [frag])
        self.assertEqual({d["path"] for d in packed["dependencies"]["models"]}, set(frag["models"]))
        self.assertEqual(len(packed["entities"]), 3)
        for e, ((bx, bz, band), pieces) in zip(packed["entities"], self.blocks.items(), strict=True):
            transform, model = e["components"]
            p = transform["position"]
            self.assertAlmostEqual(p["y"], 0.055 + band)
            shift = (0.015 + band) * np.sqrt(1.5)
            self.assertAlmostEqual(p["x"] - shift, bx * 640)
            self.assertAlmostEqual(p["z"] - shift, bz * 640)
            path = model["filename"]
            self.assertTrue(path.startswith("data/hd/env/model/pd2r_marsh/delta/water_"))
            self.assertEqual(frag["models"][path], water.RIVER)
            self.assertTrue((self.out / "data" / liquid.lod0(path)).is_file())
            tree = self.saved[path]
            self.assertEqual([t["FromFileName"] for t in tree["Textures"]], frag["deps"]["textures"])
            self.assertAlmostEqual(tree["Materials"][0]["ExtendedData"].obj["WaterFlowDirection"], np.pi / 2)
            mesh = tree["Meshes"][0]
            verts, pos, uv, indices = liquid.geometry(mesh)
            expected = np.concatenate(pieces)
            self.assertEqual(len(verts), 4 if len(expected) == 2 else 3)
            self.assertTrue(all(v["Position"][1] == 0 for v in verts))
            np.testing.assert_array_equal(uv[indices] * 256, expected)
            np.testing.assert_allclose(pos[indices], (expected - (bx * 64, bz * 64)) * 10, atol=0.02)
            for end, bound in (("Min", np.min), ("Max", np.max)):
                box = mesh["ExtendedData"].obj["bb" + end]
                self.assertEqual(box, mesh["BoneBindings"][0]["OBB" + end])
                np.testing.assert_array_equal(box[::2], np.float32(bound(pos, axis=0)))

    def test_custom_donor_material_projection_and_encoding(self):
        def write(wet, path):
            self.assertIs(wet, self.wet)
            path.write_bytes(b"custom")

        model = "data/hd/env/model/sewer.model"
        frag = self.emit(flow="data/hd/sewer.texture", preset="hd/env/preset/sewer.json", model=model,
                         flow_suffix="/sewer.texture", write_flow=write, lift=0.004, transmission=0.2, foam=0.1, direction=0)
        self.assertEqual(list(frag["models"].values()), [model])
        self.assertEqual((self.out / frag["deps"]["textures"][1]).read_bytes(), b"custom")
        p = frag["add"][0]["components"][0]["position"]
        self.assertAlmostEqual(p["y"], 0.044)
        self.assertAlmostEqual(p["z"], 0.004 * np.sqrt(1.5))
        constants = next(iter(self.saved.values()))["Materials"][0]["ExtendedData"].obj
        self.assertAlmostEqual(constants["WaterTransmissionDistanceMax"], 0.2)
        self.assertAlmostEqual(constants["ShoreFoamDepth"], 0.1)
        self.assertEqual(constants["WaterFlowDirection"], 0)

    def test_shallow_and_normal_defaults_preserve_donor(self):
        tree = donor(None)
        original = {"ShallowAlbedo": [0.1, 0.2, 0.3], "ShallowAlpha": 0.55,
                    "DeepAlpha": 1.0, "WaterFlowNormalIntensity": 0.8}
        tree["Materials"][0]["ExtendedData"].obj.update(original)
        self.emit(tree=tree, flow_suffix=None)
        for model in self.saved.values():
            constants = model["Materials"][0]["ExtendedData"].obj
            self.assertEqual({k: constants[k] for k in original}, original)

    def test_shallow_and_normal_overrides_keep_deep_alpha(self):
        tree = donor(None)
        constants = tree["Materials"][0]["ExtendedData"].obj
        constants.update(ShallowAlbedo=[0, 0, 0], ShallowAlpha=1, DeepAlpha=0.75, WaterFlowNormalIntensity=1)
        self.emit(tree=tree, flow_suffix=None, shallow_rgba=(0.1, 0.2, 1, 0), normal_intensity=2.3)
        self.assertEqual(constants["ShallowAlbedo"], np.float32([0.1, 0.2, 1]).tolist())
        self.assertEqual(constants["ShallowAlpha"], 0)
        self.assertEqual(constants["DeepAlpha"], 0.75)
        self.assertEqual(constants["WaterFlowNormalIntensity"], float(np.float32(2.3)))

    def test_invalid_shallow_and_normal_overrides(self):
        for rgba in ((1, 1, 1), (1, 1, 1, -0.1), (1.1, 0, 0, 0), (0, np.nan, 0, 0), (0, 0, 0, np.inf)):
            with self.subTest(rgba=rgba), self.assertRaisesRegex(ValueError, "RGBA"):
                self.emit(shallow_rgba=rgba)
        for value in (-1, np.nan, np.inf, 1e40, [1], "strong"):
            with self.subTest(value=value), self.assertRaisesRegex(ValueError, "normal intensity"):
                self.emit(normal_intensity=value)
        with self.assertRaisesRegex(ValueError, "ShallowAlbedo"):
            self.emit(shallow_rgba=(0, 0, 0, 0))
        tree = donor(None)
        tree["Materials"][0]["ExtendedData"].obj["ShallowAlbedo"] = [0, 0, 0]
        with self.assertRaisesRegex(ValueError, "ShallowAlpha"):
            self.emit(tree=tree, flow_suffix=None, shallow_rgba=(0, 0, 0, 0))
        with self.assertRaisesRegex(ValueError, "WaterFlowNormalIntensity"):
            self.emit(normal_intensity=0)
        self.assertFalse(self.out.exists())

    def test_constant_current_keeps_direction_without_a_texture(self):
        with patch.object(liquid, "flow") as flow:
            frag = self.emit(flow=None, flow_suffix=None)
        flow.assert_not_called()
        self.assertEqual(frag["deps"]["textures"], ["data/hd/normal.texture"])
        self.assertFalse(list(self.out.rglob("*.texture")))
        self.assertEqual(next(iter(self.saved.values()))["Materials"][0]["ExtendedData"].obj["WaterFlowDirection"], 0.25)

    def check_ice(self, name, biome):
        frag = self.emit(tree=ice_donor(name, biome), model=f"{water.ICE_MODEL}{name}.model",
                         flow_suffix=f"/{name}_flow.texture", write_flow=lambda wet, path: path.write_bytes(b"flow"))
        expected = [*ICE_PATHS, "data/hd/env/texture/pd2r_water/delta/river_flow.texture"]
        self.assertEqual(frag["deps"]["textures"], expected)
        tree, = self.saved.values()
        self.assertEqual([t["FromFileName"] for t in tree["Textures"]], expected)
        self.assertEqual(tree["Textures"], [m["Map"]["Texture"] for m in tree["Materials"][0]["Maps"]])

    def test_ice_biome_placeholder_uses_material_textures(self):
        self.check_ice("riverice01", True)

    def test_ice_empty_list_uses_material_textures(self):
        self.check_ice("poolroom01", False)

    def reject_ice(self, tree, model=water.ICE_MODEL + "riverice01.model", suffix="/riverice01_flow.texture"):
        with self.assertRaises(ValueError):
            self.emit(tree=tree, model=model, flow_suffix=suffix)
        self.assertFalse(self.out.exists())

    def test_ice_rejects_malformed_cardinality(self):
        for count in (0, 1, 3, 5):
            with self.subTest(maps=count):
                tree = ice_donor()
                mat, = tree["Materials"]
                mat["Maps"] = (mat["Maps"] * 2)[:count]
                self.reject_ice(tree)
        for count in (0, 2, 4):
            with self.subTest(textures=count):
                tree = ice_donor()
                tree["Textures"] *= count
                self.reject_ice(tree)
        self.reject_ice(ice_donor(), suffix="/water_ocean01_NRM.texture")

    def test_ice_rejects_wrong_references_and_material(self):
        for i in range(4):
            with self.subTest(index=i):
                tree = ice_donor()
                tex = tree["Materials"][0]["Maps"][i]["Map"]["Texture"]
                tex["FromFileName"] = "other/" + Path(tex["FromFileName"]).name
                self.reject_ice(tree)
        tree = ice_donor()
        tree["Textures"][0]["FromFileName"] = "other.biome"
        self.reject_ice(tree)
        tree = ice_donor()
        tree["Materials"][0]["Maps"][1]["Usage"] = "NormalTexture"
        self.reject_ice(tree)
        tree = ice_donor()
        tree["Materials"][0]["ExtendedData"].obj["technique"] = "LavaMaterial"
        self.reject_ice(tree)

    def test_unrelated_donors_still_require_matching_texture_counts(self):
        for model in (water.RIVER, "data/hd/env/model/other/riverice01.model", water.ICE_MODEL + "riverice06.model"):
            for biome in (False, True):
                with self.subTest(model=model, biome=biome):
                    self.reject_ice(ice_donor(biome=biome), model=model)

    def test_invalid_inputs_never_publish_a_fragment(self):
        for opts in ({"flow_suffix": None}, {"flow_suffix": "/wrong.texture"}, {"namespace": "../escape"}, {"lift": 0.02}):
            with self.subTest(opts=opts), self.assertRaises(ValueError):
                self.emit(**opts)
        for tris in (self.tris[:, ::-1], self.tris + 1, self.tris[0]):
            self.blocks[1, 0, 0] = [tris]
            with self.assertRaises(ValueError):
                self.emit()
        with self.assertRaises(ValueError):
            water.emit("delta", self.blocks, self.wet.astype("uint8"), self.out)
        self.assertFalse(self.out.exists())


if __name__ == "__main__":
    unittest.main()
