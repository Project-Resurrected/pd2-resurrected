"""Cold and lightning throwing potions draw their own bottles, and both HD index files list them."""

import json
from pathlib import Path
import struct
import sys
import unittest

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import throwing_potions  # noqa: E402

DATA = Path(__file__).resolve().parents[2] / "files"
SIZES = {"small": ("s", "strangling_gas_potion"), "medium": ("m", "choking_gas_potion"), "large": ("l", "rancid_gas_potion")}
KINDS = {"cold": ("c", "cold"), "lightning": ("l", "light")}
FOLDER = "data/hd/items/weapon/potion"


def fnv(path):
    h = 0x811c9dc5
    for c in path.lower().encode():
        h = ((h ^ c) * 0x1000193) & 0xffffffff
    return h


class ThrowingPotionModels(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.missiles = json.loads((DATA / "data/hd/missiles/missiles.json").read_bytes())
        cls.cache = {r["filename"].lower(): r for r in json.loads((DATA / "data/hd/texture_desc_cache.json").read_bytes())}
        table = (DATA / "data/hd/model_lod_desc.bin").read_bytes()
        n, at = struct.unpack_from("<2i", table)
        entries = (table[4 + at + 44 * i:4 + at + 44 * (i + 1)] for i in range(n))
        cls.models = {struct.unpack_from("<I", e)[0]: e[4:29] + e[32:36] for e in entries}  # bounds, LOD mask, LOD count

    def test_each_potion_draws_its_own_model(self):
        for kind, (letter, part) in KINDS.items():
            for size, (s, gas) in SIZES.items():
                with self.subTest(kind=kind, size=size):
                    name = f"{kind}_potion_{size}"
                    model, texture = f"{FOLDER}/{name}/{name}.model", f"{FOLDER}/{name}/{name}_alb.texture"
                    unit = json.loads((DATA / f"data/hd/items/weapon/pd2/inv{letter}p{s}.json").read_bytes())
                    self.assertEqual([m["path"] for m in unit["dependencies"]["models"]], [model])
                    self.assertIn(texture, [t["path"] for t in unit["dependencies"]["textures"]])
                    missile = self.missiles[f"tpot_{part}_{size}"]
                    self.assertEqual(missile, f"msl{letter}p{s}")
                    thrown = json.loads((DATA / f"data/hd/missiles/{missile}.json").read_bytes())["dependencies"]
                    self.assertEqual([m["path"] for m in thrown["models"]], [model])
                    effect = (DATA / thrown["particles"][0]["path"]).read_bytes()
                    self.assertIn(model.encode(), effect)
                    self.assertNotIn(b"gas_potion", effect)
                    for lod in range(5):
                        self.assertIn(texture.encode(), (DATA / model.replace(".model", f"_lod{lod}.model")).read_bytes())
                    self.assertEqual(self.models[fnv(model)], self.models[fnv(f"{FOLDER}/{gas}/{gas}.model")])
                    fmt, width, height = struct.unpack_from("<III", (DATA / texture).read_bytes(), 4)
                    row = self.cache[texture]
                    self.assertEqual((fmt & 0xffff, width, height, fmt >> 24),
                                     (row["format"], row["width"], row["height"], row["levels"]))

    def test_gas_potions_fly_as_their_own_size(self):
        self.assertEqual([self.missiles[f"tpot_gas_{s}"] for s in SIZES], ["mslgpl", "mslgpm", "mslgps"])

    def test_only_the_liquid_changes_colour(self):
        green, cork = (30, 160, 40, 255), (150, 95, 45, 255)
        for kind, strongest in (("cold", 2), ("lightning", 0)):
            with self.subTest(kind=kind):
                liquid, same = throwing_potions.recolor(np.array([[green, cork]], np.uint8), *throwing_potions.KINDS[kind][2:])[0]
                self.assertEqual(int(np.argmax(liquid[:3])), strongest)
                self.assertEqual(tuple(same), cork)


if __name__ == "__main__":
    unittest.main()
