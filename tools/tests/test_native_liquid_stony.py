"""Blood Moon's entity budget and Skovos material selection."""
import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import native_lava_maps as maps
import native_liquid_stony as stony


class StonyTests(unittest.TestCase):
    def test_discovery_and_terrain_exclusions(self):
        self.assertEqual(maps.modules()["stony"].MAPS, (
            "tristmap", "tristmapv2", "tristmapv3", "skovosstrongholdv1", "skovosstrongholdv2"))
        self.assertEqual(stony.ENTITY_LIMITS, {"tristmap": 6200})
        for name in stony.MAPS:
            self.assertEqual(stony.kind(name, (2, 24)), "fill")
            self.assertEqual(stony.kind(name, (4, 10)), "bank")
            for key in ((4, 0), (4, 9), (20, 1), (22, 1), (23, 13)):
                self.assertIsNone(stony.kind(name, key))
        for key in ((16, 5), (17, 10), (21, 22)):
            self.assertIsNone(stony.kind("tristmap", key))
            self.assertIsNotNone(stony.kind("skovosstrongholdv1", key))

    def test_tristmap_river_footprint_fits_seven_blocks_without_removing_art(self):
        try:
            import native_shore as shore
        except (ImportError, ValueError) as e:
            self.skipTest(str(e))
        data = Path(__file__).resolve().parents[2] / "files/data"
        layers = shore.Ds1.read(data / "global/tiles/pd2r25d/tristmap.ds1").floors()
        blocks = set()
        for layer in layers:
            for z, x in zip(*layer.nonzero()):
                word = int(layer[z, x])
                if stony.kind("tristmap", (word >> 20 & 63, word >> 8 & 63)):
                    blocks.add((x // shore.liquid.BLOCK, z // shore.liquid.BLOCK))
        self.assertEqual(len(blocks), 7)
        count = len(json.loads((data / maps.preset("tristmap")).read_bytes())["entities"])
        self.assertLessEqual(count + len(blocks), maps.entity_limit(stony, "tristmap", data))
