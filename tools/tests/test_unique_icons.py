"""Tests for the uniques' HD inventory icons (tools/make_unique_icons.py).

Reads the committed art, sprites and uniques.json. Run: python -m unittest discover -s tools/tests -p test_unique_icons.py
"""

import json
import re
import struct
import sys
import unittest
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import make_unique_icons as mui  # noqa: E402

SPRITE_HEAD = struct.Struct("<4sHHIIIIIIII")  # as modkit's images.write_sprite packs it
MAP_CODE = re.compile(r"m\d\d")


def sprite_head(path: Path) -> tuple:
    data = path.read_bytes()
    head = SPRITE_HEAD.unpack(data[:SPRITE_HEAD.size])
    magic, version, frame_width, width, height, _, frames, _, _, size, _ = head
    return magic, version, frame_width, width, height, frames, size, len(data) - SPRITE_HEAD.size


class UniqueIcons(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.plan = mui.plan()
        entries = json.loads(mui.UNIQUES_JSON.read_text(encoding="utf-8-sig"))
        cls.uniques = {k: v for e in entries for k, v in e.items()}

    def test_every_png_has_a_unique(self):
        self.assertEqual(len(self.plan), len(list(mui.ART.glob("*.png"))))
        self.assertEqual(len(self.plan), 53)

    def test_uniques_point_at_their_icon(self):
        for item in self.plan:
            with self.subTest(item["key"]):
                tiers = self.uniques[item["key"]]
                self.assertEqual(set(tiers.values()), {item["asset"]})
                self.assertTrue(item["asset"].endswith(f"/unique_{item['key']}"))

    def test_sprites_fill_the_footprint(self):
        for item in self.plan:
            with self.subTest(item["key"]):
                width, height = item["size"]
                lowend = item["sprite"].with_name(item["sprite"].name.replace(".sprite", ".lowend.sprite"))
                for path, w, h in ((item["sprite"], width, height), (lowend, width // 2, height // 2)):
                    magic, version, frame_width, sw, sh, frames, size, pixels = sprite_head(path)
                    self.assertEqual((magic, version, frames), (b"SpA1", 31, 1), path)
                    self.assertEqual((frame_width, sw, sh), (w, w, h), path)
                    self.assertEqual(size, pixels, path)
                    self.assertEqual(size, w * h * 4, path)

    def test_every_icon_has_a_ground_model(self):
        """D2R draws a dropped item from its asset's unit file: without one the item is invisible on the ground."""
        for item in self.plan:
            with self.subTest(item["key"]):
                unit = json.loads(item["unit"].read_text(encoding="utf-8-sig"))
                self.assertEqual(unit["type"], "UnitDefinition")
                self.assertTrue(unit["dependencies"]["models"])

    def test_maps_keep_their_tier_icons(self):
        """No unique map gets an icon here: they keep their tier icons (#2814)."""
        maps = {re.sub(r"[^a-z0-9]", "", r["index"].lower()) for r in mui.rows("uniqueitems.txt")
                if MAP_CODE.fullmatch(r.get("code", ""))}
        self.assertTrue(maps)
        planned = {i["key"].replace("_", "") for i in self.plan}
        self.assertFalse(maps & planned)
        for key, tiers in self.uniques.items():
            if key.replace("_", "") in maps:
                self.assertFalse(any("/unique_" in v for v in tiers.values()), key)

    def test_icon_follows_the_spawnable_row(self):
        """Crackleshot has a spawnable 6hb row and an unspawnable 6sb one: the icon follows the one that drops."""
        self.assertEqual(mui.unique_codes()["crackleshot"], {"6hb"})

    def test_no_icon_is_tinted(self):
        """#3845: invtransform is meant for the base item's picture and would shift the colors of the unique's own icon."""
        planned = {i["key"].replace("_", "") for i in self.plan}
        tinted = [r["index"] for r in mui.rows("uniqueitems.txt") if r["spawnable"] == "1" and r["invtransform"]
                  and re.sub(r"[^a-z0-9]", "", r["index"].lower()) in planned]
        self.assertEqual(tinted, [])

    def test_fit_scales_and_centres_an_odd_size(self):
        out = mui.fit(Image.new("RGBA", (94, 255), (255, 0, 0, 255)), 98, 294)
        self.assertEqual(out.size, (98, 294))
        box = out.getbbox()
        self.assertEqual((box[0], box[2]), (0, 98))  # width is the limit: 94 -> 98
        self.assertLessEqual(abs(box[1] - (294 - box[3])), 1)  # centred vertically


if __name__ == "__main__":
    unittest.main()
