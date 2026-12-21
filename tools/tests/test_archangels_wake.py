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
        # The wings never cover the arch's interior, which the hollow darkens and the violet depths fill.
        x, y = wake.grid(wake.FAR, wake.WINGS)
        inside = wake.arch(x, y) < -.3
        for name in ("wings0", "wings1"):
            wing = self.masks[name]
            self.assertLess(wing[inside].max(), .2, name)
            self.assertGreater(wing[(x < -wake.HALF_WIDTH - 1) & (y > 0)].max(), .5, name)  # left
            self.assertGreater(wing[(x > wake.HALF_WIDTH + 1) & (y > 0)].max(), .5, name)  # right
        x, y = wake.grid(wake.NEAR)
        inside = wake.arch(x, y) < -.3
        self.assertGreater(self.masks["hollow"][inside].min(), .99)
        self.assertGreater(np.mean(self.masks["depths0"][inside]), .15)
        violet = {name: rgb for name, rgb, *_ in wake.layers() if name.startswith("depths")}
        for red, green, blue in violet.values():
            self.assertGreater(blue, 2 * red)
        for name, (red, green, blue), *_ in wake.layers():
            if name.startswith("wings"):
                self.assertTrue(red >= green >= blue, name)  # white to gold, never violet


if __name__ == "__main__":
    unittest.main()
