"""The inventory Cosmetics tab sprites (tools/make_cosmetics_tab_art.py) match the frames the layout names."""
import struct
import unittest
from pathlib import Path

PANEL = Path(__file__).resolve().parents[2] / "files/data/hd/global/ui/panel/pd2r"
HEAD = struct.Struct("<4sHHIIIIIIII")  # D2R .sprite version 31 (modkit images.py)
FRAMES = {"cosmetics_tab": (300, 60, 3), "cosmetics_option": (210, 56, 4), "cosmetics_selected": (210, 56, 1),
          "cosmetics_backdrop": (490, 392, 1)}


class CosmeticsTabArt(unittest.TestCase):
    def test_frames(self):
        for name, (fw, h, n) in FRAMES.items():
            for suffix, div in ((".sprite", 1), (".lowend.sprite", 2)):
                data = (PANEL / (name + suffix)).read_bytes()
                magic, version, frame, width, height, _, frames, _, _, length, _ = HEAD.unpack_from(data)
                self.assertEqual((magic, version, frame, width, height, frames),
                                 (b"SpA1", 31, fw // div, fw * n // div, h // div, n), name + suffix)
                self.assertEqual(length, width * height * 4, name + suffix)


if __name__ == "__main__":
    unittest.main()
