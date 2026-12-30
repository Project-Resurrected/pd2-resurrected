"""Travincal and sewer masks on synthetic floor variants. No CASC or map build."""
import json
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import native_lava_maps as maps
import native_liquid_blood as blood
import native_liquid_sewers as sewers

try:
    import numpy as np
    import native_shore as shore
    import native_water as water
except (ImportError, ValueError) as e:
    raise unittest.SkipTest(f"shore masks need numpy, scipy and the toolkit: {e}")


def tile(rgb):
    art = np.zeros((80, 160, 4), np.uint8)
    art[shore.liquid.DIAMOND] = (*rgb, 255)
    art[-1] = 0
    return art


class BloodSewerTests(unittest.TestCase):
    def test_driver_discovers_only_the_assigned_presets_and_keys_the_ds1s(self):
        modules = maps.modules()
        for slug, names in (
            ("blood", ("riverofblood", "riverofblood2", "riverofblood3", "riverofblood4", "lucionvault")),
            ("sewers", ("sewermap1", "sewermap2", "sewermap3")),
        ):
            module = modules[slug]
            self.assertEqual(module.MAPS, names)
            self.assertCountEqual(module.SOURCES, ("native_shore.py", "native_water.py"))
            for name in names:
                ds1, = module.extra_inputs(name)
                self.assertEqual(ds1, maps.DATA / f"global/tiles/pd2r25d/{name}.ds1")
                self.assertTrue(ds1.is_file())
            context = SimpleNamespace(out=Path("out"), run=Mock())
            self.assertEqual(module.build(context), [context.out / slug])
            context.run.assert_called_once_with(f"native_liquid_{slug}.py", "--out", context.out / slug)

    def test_no_cross_band_joins_in_these_presets(self):
        # A second floor band could round a wet edge at a different scale.
        # Recheck the projected join before accepting such a map export.
        for name in blood.MAPS + sewers.MAPS:
            entities = json.loads((maps.DATA / maps.preset(name)).read_bytes())["entities"]
            heights = {e["components"][0]["position"]["y"] for e in entities
                       if e["name"].startswith("mxc_") and "/rock_" in e["components"][1].get("filename", "")}
            self.assertEqual(heights, {0.0}, name)

    def test_terraces_are_wet_only_at_the_pool_and_gore_stays_dry(self):
        art = tile((16, 4, 0))
        for seq in (0, 30, 31):
            np.testing.assert_array_equal(blood.paint("riverofblood", (0, 46, seq, 0), art), art[..., 3] != 0)
        for style, seq in ((46, 16), (46, 18), (46, 19), (46, 20), (47, 0), (48, 7), (48, 13)):
            self.assertFalse(blood.paint("riverofblood", (0, style, seq, 0), art).any())
        art[:, :80] = (64, 52, 40, 255)
        art[25:30, 50:60] = (36, 0, 0, 255)  # spatter
        wet = blood.paint("riverofblood", (0, 48, 19, 0), art)
        self.assertFalse(wet[:, :80].any())
        self.assertTrue(wet[40, 100])

    def test_bones_and_their_shadow_cut_a_hole_in_the_blood(self):
        art = tile((24, 8, 4))
        art[30:50, 69:91] = (4, 4, 0, 255)
        art[32:48, 71:89] = (100, 96, 80, 255)
        floor = SimpleNamespace(keys=[(0, 46, 1, 4)], tiles=[art])
        with patch.object(blood, "layout", return_value=(floor, {(0, 0): ((0, 0),)})), patch.object(water, "emit") as emit:
            blood.generate("riverofblood", None, None, Path("out"))
        blocks = emit.call_args.args[1]
        tris, = blocks[0, 0, 0]
        seen = shore.liquid.covered(tris * shore.FINE, shore.FINE)
        self.assertFalse(seen[30:34, 30:34].any())
        self.assertTrue(seen[4, 4])

    def test_moat_leaves_large_bloodstains_on_the_circular_steps_static(self):
        art = tile((64, 52, 40))
        art[32:47, 72:87] = (36, 0, 0, 255)
        art[24:56, 90:115] = (16, 4, 0, 255)
        ds1, = blood.extra_inputs("lucionvault")
        layer = shore.Ds1.read(ds1).floors()[0]
        for x, z, seq in ((44, 15, 22), (45, 16, 18)):
            style, sequence = shore.liquid.st.cell_key(int(layer[z, x]))
            self.assertEqual((style, sequence & 63), (48, seq))
            wet = blood.paint("lucionvault", (0, style, seq, 0), art)
            self.assertFalse(wet[32:47, 72:87].any())
            self.assertTrue(wet[24:56, 90:115].all())

    def test_arch_shadows_debris_and_masonry_are_dry(self):
        art = tile(sewers.WATER)
        for style, seq in ((20, 0), (21, 0), (35, 7), (45, 1), (45, 3)):
            self.assertFalse(sewers.paint("sewermap1", (0, style, seq, 0), art).any())
        art[36:44, 73:77] = art[36:44, 83:87] = (20, 28, 4, 255)
        art[32:48, 53:66] = (12, 8, 0, 255)  # underwater shadow in the basin
        art[:, 105:] = (40, 36, 28, 255)
        art[:, :45, 3] = 0
        wet = sewers.paint("sewermap1", (0, 45, 16, 3), art)
        self.assertFalse(wet[36:44, 73:87].any())
        self.assertTrue(wet[40, 60])
        for seq in (9, 11, 16, 17, 18, 19, 20):
            wet = sewers.paint("sewermap1", (0, 45, seq, 0), art)
            self.assertFalse(wet[:, :45].any() or wet[:, 105:].any())
            self.assertEqual(wet[40, 60], seq == 16)

    def test_boat_covers_the_lower_basin_only_where_opaque(self):
        boat = np.zeros((80, 160, 4), np.uint8)
        boat[:, 70:90] = (56, 40, 20, 255)
        floor = SimpleNamespace(keys=[(0, 45, 16, 0), (0, 35, 7, 0)], tiles=[tile(sewers.WATER), boat])
        layers = {(0, 0): ((0, 0), (1, 0.03))}
        hull = (boat[..., 3] >= 128)[shore.SAMPLES]
        with patch.object(shore, "layout", return_value=(floor, layers)), patch.object(water, "emit") as emit:
            sewers.generate("sewermap2", None, None, Path("out"))
        _, blocks, wet, _ = emit.call_args.args
        self.assertEqual(set(blocks), {(0, 0, 0)})
        tris, = blocks[0, 0, 0]
        seen = shore.liquid.covered(tris * shore.FINE, shore.FINE)
        self.assertFalse(seen.diagonal().any())
        self.assertFalse((seen & hull).any())
        self.assertTrue(wet[3, 0] and wet[0, 3])
        self.assertEqual(emit.call_args.kwargs["namespace"], "sewers")
        self.assertEqual(emit.call_args.kwargs["flow_suffix"], "/sewerew_flow.texture")

    def test_moat_keeps_the_stock_constant_current(self):
        floor = SimpleNamespace(keys=[(0, 46, 0, 0)], tiles=[tile((16, 4, 0))])
        with patch.object(blood, "layout", return_value=(floor, {(0, 0): ((0, 0),)})), patch.object(water, "emit") as emit:
            blood.generate("lucionvault", None, None, Path("out"))
        options = emit.call_args.kwargs
        self.assertEqual(options["namespace"], "blood")
        self.assertTrue(options["preset"].endswith("/mephcomp.json"))
        self.assertTrue(options["model"].endswith("/blood_plane_large01.model"))
        self.assertIsNone(options["flow_suffix"])

    def test_wrong_palette_or_split_atlas_cannot_pass_as_a_matching_export(self):
        for module, key in ((blood, (0, 46, 0, 0)), (sewers, (0, 45, 16, 0))):
            export = Mock()
            export.glob.return_value = []
            floor = SimpleNamespace(keys=[key], tiles=[tile((0, 0, 0))])
            with patch.object(shore.liquid, "Floor", return_value=floor), patch.object(shore, "stacks"):
                with self.assertRaisesRegex(ValueError, "unrecognised"):
                    module.fits(module.MAPS[0], None, export)
                export.glob.return_value = ["other"]
                with self.assertRaisesRegex(ValueError, "single floor atlas"):
                    module.fits(module.MAPS[0], None, export)
