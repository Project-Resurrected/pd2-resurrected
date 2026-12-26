"""Mountain key selection and the custom rivers' DS1 collision flags."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import native_lava_maps as maps
import native_liquid_mountain as mountain
from native_map_rooms import NO_WALK


class MountainTests(unittest.TestCase):
    def test_rotated_rivers_exclude_snow_ice_hot_rock_and_bridge_decks(self):
        self.assertEqual(maps.modules()["mountain"].MAPS, (
            "descend", "descend_2", "descend_3", "descend_4", "dakenshar", "zharrivers"))
        for name in mountain.MAPS:
            for key in ((20, 0), (21, 4)):
                self.assertEqual(mountain.kind(name, key), "bank")
            for key in ((6, 0), (26, 22), (30, 9), (48, 13), (51, 0), (60, 26)):
                self.assertIsNone(mountain.kind(name, key))
        for name in mountain.DESCENT:
            self.assertEqual(mountain.kind(name, (2, 21)), "fill")
            self.assertEqual(mountain.kind(name, (30, 14)), "bank")
            self.assertEqual(mountain.kind(name, (16, 6)), "pond")
            self.assertIsNone(mountain.kind(name, (40, 0)))

    def test_both_custom_fills_are_blocked_in_the_committed_layouts(self):
        try:
            import native_shore as shore
        except (ImportError, ValueError) as e:
            self.skipTest(str(e))
        tiles = Path(__file__).resolve().parents[2] / "files/data/global/tiles/pd2r25d"
        for name, expected in (("dakenshar", 4417), ("zharrivers", 6916)):
            ds = shore.Ds1.read(tiles / f"{name}.ds1")
            count = 0
            for layer in ds.floors():
                visible = (layer & shore.liquid.st.HIDDEN) == 0
                fill = visible & ((layer >> 20 & 63) == 40) & ((layer >> 8 & 63) <= 1)
                self.assertTrue((layer[fill] & NO_WALK).all())
                count += int(fill.sum())
            self.assertEqual(count, expected)
            for key in ((40, 0), (40, 1)):
                self.assertEqual(mountain.kind(name, key), "fill")
            self.assertIsNone(mountain.kind(name, (2, 24)))
