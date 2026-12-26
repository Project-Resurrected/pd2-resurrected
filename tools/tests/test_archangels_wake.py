"""Archangel's Wake (#3541): the committed portal effect, masks and bindings match tools/archangels_wake.py, and the
art keeps its violet opening clear of the wings."""
import json
from pathlib import Path
import re
import sys
from tempfile import TemporaryDirectory
import unittest

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import archangels_wake as wake  # noqa: E402


class ArchangelsWake(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.masks = dict(wake.masks())

    def test_generator_reproduces_committed_effect_and_bindings(self):
        data = wake.particles()
        self.assertEqual(data, wake.OUTPUT.read_bytes())
        for path in wake.DEFINITIONS:
            committed = path.read_bytes()
            self.assertEqual(wake.bind(wake.unbind(committed), data), committed, path.name)
            root = next(e for e in json.loads(committed)["entities"] if e["name"] == "entity_root")
            streams = next(c["vfx"] for c in root["components"] if c["type"] == "VfxVariantComponent")
            self.assertEqual(len(streams), wake.VARIANT + 1)
            self.assertTrue(streams[wake.VARIANT]["filename"].endswith(wake.OUTPUT.name))
        with TemporaryDirectory() as temp:
            out = Path(temp)
            cache = Path("hd/texture_desc_cache.json")
            (out / "hd").mkdir()
            (out / cache).write_bytes((wake.DATA / cache).read_bytes())
            wake.eclipse.write_masks(out, wake.MASK, self.masks.items)
            written = [p for p in out.rglob("*") if p.is_file()]
            self.assertEqual(len(written), len(self.masks) + 1)
            for path in written:
                self.assertEqual(path.read_bytes(), (wake.DATA / path.relative_to(out)).read_bytes(), str(path))

    def test_no_transform_runs_in_place(self):
        # A page holds the cards of every Wake in view. D2R's xform_* with its result in the argument's register adds the
        # position twice to all but the first; none of the stock effects' 47,000 calls does it.
        from assetkit.fx import api

        calls = 0
        for script in api.cb.scripts(api.parse_file(wake.OUTPUT.read_bytes())):
            text = api.cb.script_text(script)
            names = dict(re.findall(r"^\.fn (\d+) (\S+)$", text, re.M))
            for index, result, args in re.findall(r"^call\S* #(\d+) (\w+)\.\w+ <- ([^;\n]*)", text, re.M):
                if names[index].startswith("xform_"):
                    calls += 1
                    self.assertNotRegex(args, rf"\b{result}\.", f"object {script.obj}")
        self.assertGreaterEqual(calls, 2 * len(list(wake.layers())))  # both evolve kinds of every card

    def test_every_layer_draws_its_own_mask(self):
        names = [spec[0] for spec in wake.layers()]
        self.assertEqual(set(names), set(self.masks))
        textures = {p["string"] for r in wake.eclipse.graph.load(wake.OUTPUT.read_bytes()).renderers
                    for p in r.props.values() if p["type"] == "texture" and p["string"]}
        # the template's light keeps its stock white texture
        self.assertEqual(textures - {"data/hd/vfx/textures/default/White.texture"},
                         {wake.MASK + name + ".texture" for name in self.masks})

    def test_wings_frame_a_clear_violet_opening(self):
        # Check in each mask's own coordinates, including the small tip cards.
        for name, rgb, rect, *_ in wake.layers():
            if name.startswith(("upper", "lower", "gold", "frame")):
                x, y = wake.grid(rect)
                image = self.masks[name]
                self.assertGreater(image.max(), .2, name)
                limit = .01 if name.startswith(("upper", "lower")) else .4
                self.assertLess(image[wake.door(x, y) < -40].max(initial=0), limit, name)
                if name.startswith(("upper", "lower")):
                    wrong_side = x > wake.CX + 60 if "L" in name else x < wake.CX - 60
                    self.assertLess(image[wrong_side].max(initial=0), .05, name)
                    # A sub-quantization Gaussian tail is invisible in BC4.
                    border = max(image[[0, -1], :].max(), image[:, [0, -1]].max())
                    self.assertLess(border, (.5 / 255) ** 2, name)
            red, green, blue = rgb
            if name.startswith(("depths", "vortex", "stars")):
                self.assertGreater(blue, 1.5 * red, name)
            if name.startswith(("upper", "lower", "gold", "frame", "flow", "arcs", "pool", "stream")):
                self.assertTrue(red >= green >= blue, name)
        x, y = wake.grid(wake.INNER)
        inside = wake.door(x, y) < -20
        self.assertGreater(self.masks["hollow"][inside].min(), .99)
        self.assertGreater(np.mean([self.masks[f"depths{k}"][inside].mean() for k in range(3)]), .015)

    def test_halo_facets_and_negative_spaces(self):
        # Fixed design coordinates, independent of the generating splines.
        for key, rect, lit, gaps in (
            ("arcs0", wake.RING_BACK, [(323, 321), (425, 249), (670, 189), (770, 192), (811, 224)],
             [(370, 284), (639, 191), (696, 190), (829, 227), (634, 414)]),
            ("arcs1", wake.RING_FRONT, [(343, 511), (445, 622), (621, 665), (808, 606), (916, 434)],
             [(391, 590), (583, 664), (697, 654), (852, 569), (785, 329)]),
        ):
            x, y = wake.grid(rect)
            for px, py in lit:
                self.assertGreater(self.masks[key][np.hypot(x - px, y - py) < 4].max(), .04, (key, px, py))
            for px, py in gaps:
                self.assertLess(self.masks[key][np.hypot(x - px, y - py) < 3].max(), .01, (key, px, py))

    def test_native_unfurl_and_idle_deformation(self):
        from assetkit.fx.sim import Sim, SimContext

        # Single samples of age-driven scripts, without a graphics adapter.
        effect = wake.eclipse.graph.load(wake.OUTPUT.read_bytes())
        effect.data = wake.OUTPUT.read_bytes()
        sim = Sim(effect, attrs={"ObjectState": [1, 0., 0., 0.]}, max_dt=15,
                  ctx=SimContext(camera=np.array([0., 0., 1.])))

        def pose(seconds):
            sim.step(seconds - sim.t)
            self.assertFalse(sim.stats["errors"])
            result = {}
            for key, layer in sim.state().layers.items():
                if key.startswith("Wake "):
                    inputs, = layer.renderer_inputs.values()
                    result[key] = np.concatenate([inputs[k][0] for k in
                                                  ("Position", "Size", "Rotation", "Exposure.ExposureMultiplier")])
            self.assertEqual(len(result), len(list(wake.layers())))
            return result

        # The sustain event births the cards on the second update.
        sim.step(.033)
        early, middle, start, moving, end = map(pose, (.067, .5, 3., 3.75, 3. + wake.LOOP))
        for key, values in start.items():
            np.testing.assert_allclose(end[key], values, atol=5e-5, err_msg=key)
            if key.endswith(" stream"):
                self.assertGreater(middle[key][-1], .01)
                self.assertLess(values[-1], .001)
        for group in wake.SILK:
            keys = [k for k in start if k.split()[-1].startswith(group)]
            self.assertGreaterEqual(len(keys), 6)
            self.assertLess(early[keys[0]][-1], .01)
            self.assertGreater(middle[keys[0]][-1], .5)
            self.assertLess(middle[keys[-1]][-1], .001)
            # A rigid card would preserve every centre-to-centre distance.
            def spacing(frame):
                return np.linalg.norm(np.diff([frame[k][:3] for k in keys], axis=0), axis=1)
            self.assertGreater(np.max(abs(spacing(start) - spacing(moving))), .05, group)
            self.assertGreater(np.linalg.norm(start[keys[-1]][:3] - moving[keys[-1]][:3]), .05, group)

        # Reconstruct the two ends of every section from the compiled
        # renderer inputs. A moving centre alone would not catch a torn seam.
        for frame in (middle, start, moving):
            for group in wake.SILK:
                for name in (group, "hem" + group):
                    cards = np.array([v for k, v in frame.items() if k.split()[-1].startswith(name)])
                    extent = next(wake.stations(name))[1][1]
                    chord = np.diff(wake.joints(name), axis=0)
                    vector = (chord[:, 0] - 1j * chord[:, 1]) * np.exp(1j * cards[:, 4])
                    radius = vector * cards[:, 3] / (2 * extent)
                    centre = cards[:, 0] + 1j * cards[:, 1]
                    np.testing.assert_allclose((centre + radius)[:-1], (centre - radius)[1:],
                                               atol=2e-5, err_msg=name)

    def test_join_and_close_lifecycle(self):
        from assetkit.fx.sim import Sim

        data = wake.OUTPUT.read_bytes()
        effect = wake.eclipse.graph.load(data)
        effect.data = data
        for state in (1, 2):
            sim = Sim(effect, attrs={"ObjectState": [state, 0., 0., 0.]})
            sim.step(.1)
            live = [layer for name, layer in sim.state().layers.items() if name.startswith("Wake ")]
            self.assertEqual(len(live), len(list(wake.layers())))
            self.assertTrue(all(layer.count == 1 for layer in live))
            # A late join must skip the opening ramp and see the full-size arch.
            frame = next(v for k, v in sim.state().layers.items() if k.endswith(" frame"))
            size = next(iter(frame.renderer_inputs.values()))["Size"].item()
            full = wake.SCENE[1] * wake.S * wake.eclipse.PORTAL_SCALE
            if state == 2:
                self.assertAlmostEqual(size / full, 1., delta=.01)
            else:
                self.assertLess(size / full, .25)
            sim.attrs_in["ObjectState"] = [3, 0., 0., 0.]
            sim.step(.5)
            self.assertFalse(any(v.count for k, v in sim.state().layers.items() if k.startswith("Wake ")))
            self.assertFalse(sim.stats["errors"])

    def test_flex_pins_roots_and_carries_bends_through_the_tips(self):
        for group in wake.SILK:
            path = wake.joints(group)
            coeff = wake.current(group, path)
            # Sample an entire cycle, including extrema between the fitted poses.
            motion = np.fft.irfft(360 * coeff, n=360, axis=0)
            np.testing.assert_allclose(motion[:, 0], 0, atol=1e-6)
            spans = np.ptp(motion, axis=0)
            self.assertGreater(spans[-1].max(), 75, group)
            self.assertGreater(spans[len(path) // 2].max(), 40, group)
            rest = np.diff(path, axis=0)
            deformed = np.diff(path + motion, axis=1)
            ratio = ((deformed[..., 0] + 1j * deformed[..., 1]) / (rest[:, 0] + 1j * rest[:, 1]))
            self.assertGreater(abs(ratio).min(), .7, group)
            self.assertLess(abs(ratio).max(), 1.35, group)
            turns = np.angle(ratio)
            self.assertLess(abs(np.diff(turns, axis=1)).max(), np.radians(20), group)
            self.assertGreater(np.ptp(turns[:, -1]), np.radians(30), group)

    def test_the_idle_portal_loops(self):
        # Every periodic term divides the loop, so the effect's own layers repeat every LOOP seconds.
        import re
        for spec in wake.layers():
            for text in (str(v) for v in spec[3:]):
                for rate in re.findall(r"t\*([0-9.]+)", text):
                    turns = float(rate) * wake.LOOP / (2 * np.pi)
                    self.assertAlmostEqual(turns, round(turns), 4, (spec[0], text))
                for period in re.findall(r"t/([0-9.]+)", text):
                    self.assertAlmostEqual(wake.LOOP / float(period), round(wake.LOOP / float(period)), 6, (spec[0], text))

    def test_the_pointed_doorway(self):
        left, right, spring, head = wake.DOOR
        self.assertLess(wake.door(np.array(wake.CX), np.array(head + 2)), 0)
        self.assertGreater(wake.door(np.array(wake.CX), np.array(head - 4)), 0)
        self.assertLess(wake.door(np.array(left + 3), np.array(700.0)), 0)
        self.assertGreater(wake.door(np.array(left - 3), np.array(700.0)), 0)
        # pointed, not round: just below the apex the doorway is far narrower than a semicircle would be
        width = (right - left) / 2
        self.assertGreater(wake.door(np.array(wake.CX + .5 * width), np.array(head + 25.0)), 0)

if __name__ == "__main__":
    unittest.main()
