"""Archangel's Wake (#3541): the committed portal effect, masks and bindings match tools/archangels_wake.py, and the
art keeps its violet opening clear of the wings."""
import json
from pathlib import Path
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
            wake.eclipse.write_masks(out, wake.MASK, wake.masks)
            written = [p for p in out.rglob("*") if p.is_file()]
            self.assertEqual(len(written), len(self.masks) + 1)
            for path in written:
                self.assertEqual(path.read_bytes(), (wake.DATA / path.relative_to(out)).read_bytes(), str(path))

    def test_every_layer_draws_its_own_mask(self):
        names = [spec[0] for spec in wake.layers()]
        self.assertEqual(set(names), set(self.masks))
        textures = {p["string"] for r in wake.eclipse.graph.load(wake.OUTPUT.read_bytes()).renderers
                    for p in r.props.values() if p["type"] == "texture" and p["string"]}
        # the template's light keeps its stock white texture
        self.assertEqual(textures - {"data/hd/vfx/textures/default/White.texture"},
                         {wake.MASK + name + ".texture" for name in self.masks})

    def test_wings_frame_a_clear_violet_opening(self):
        # The wings and frame never cover the doorway's interior, which the hollow darkens and the violet deep fills.
        x, y = wake.grid(wake.SCENE)
        inside = wake.door(x, y) < -40
        for name in ("gauzeL", "gauzeR", "threadsL", "threadsR", "gold", "frame"):
            self.assertLess(self.masks[name][inside].max(), .2, name)
        left, right = x < wake.DOOR[0] - 150, x > wake.DOOR[1] + 150
        for side in "LR":
            near, far = (left, right) if side == "L" else (right, left)
            for layer in ("gauze", "threads"):
                self.assertGreater(self.masks[layer + side][near].max(), .5, layer + side)
                self.assertLess(self.masks[layer + side][far].max(), .05, layer + side)
        x, y = wake.grid(wake.INNER)
        inside = wake.door(x, y) < -20
        self.assertGreater(self.masks["hollow"][inside].min(), .99)
        self.assertGreater(np.mean([self.masks[f"depths{k}"][inside].mean() for k in range(3)]), .015)  # the deep is never empty
        for name, (red, green, blue), *_ in wake.layers():
            if name.startswith(("depths", "vortex")):
                self.assertGreater(blue, 1.5 * red, name)  # violet
            if name.startswith(("threads", "gold", "frame", "flow", "arcs", "pool")):
                self.assertTrue(red >= green >= blue, name)  # white to gold
            if name.startswith("gauze"):
                self.assertGreater(blue, red, name)  # grey-lilac silk

    def test_rings_are_broken_fragments(self):
        # The rings are cut, not faded: along each ellipse whole spans are empty, and the back ring is cut again where the
        # arch's strands pass in front of it.
        for name, spec, card in (("arcs0", wake.BACK, wake.RING_BACK), ("arcs1", wake.FRONT, wake.RING_FRONT)):
            (cx, cy), (ra, rb), tilt, _ = spec
            a = np.radians(np.arange(0, 360, .5))
            u, v = ra * np.cos(a), rb * np.sin(a)
            px, py = cx + u * np.cos(tilt) - v * np.sin(tilt), cy + u * np.sin(tilt) + v * np.cos(tilt)
            texel = 2 * card[1] / wake.N
            col = np.clip(((px - wake.CX) / texel + wake.N / 2).astype(int), 0, wake.N - 1)
            row = np.clip(((py - card[0]) / texel + wake.N / 2).astype(int), 0, wake.N - 1)
            lit = (self.masks[name][row, col] > .2).mean()
            self.assertGreater(lit, .08, name)
            self.assertLess(lit, .5, name)

    def test_the_idle_portal_loops(self):
        # Every periodic term divides the loop, so the effect's own layers repeat every LOOP seconds.
        import re
        for spec in wake.layers():
            for text in (str(v) for v in spec[2:7]):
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
