"""Check the native portal sender against the data every peer renders."""
import json
from pathlib import Path
import re
import unittest

import data_tables

ROOT = Path(__file__).resolve().parents[2]
HEADER = (ROOT / "plugin/core-rules/cosmetic_portal.h").read_text(encoding="utf-8")


def constant(name):
    return int(re.search(rf"constexpr int {name} = (\d+);", HEADER)[1])


class CosmeticPortal(unittest.TestCase):
    def test_native_state_stat_pair(self):
        state = data_tables.committed_rows("states")[constant("State")]
        stat = data_tables.committed_rows("itemstatcost")[constant("Stat")]
        self.assertEqual(state["state"], "chronicleportal")
        self.assertEqual(state["stat"], "customization_index")
        self.assertEqual(stat["Stat"], state["stat"])

    def test_sender_bound_matches_shipped_streams(self):
        path = ROOT / "files/data/hd/objects/vfx_only/town_portal.json"
        definition = json.loads(path.read_bytes())
        root = next(e for e in definition["entities"] if e["name"] == "entity_root")
        variants = next(c["vfx"] for c in root["components"] if c["type"] == "VfxVariantComponent")
        streams = [v["filename"] for v in variants]
        self.assertEqual(len(streams), constant("VariantCount"))
        self.assertEqual([Path(p).name for p in streams[:2]],
                         ["vfx_town_portal_NewStuff.particles", "vfx_town_portal_chronicle.particles"])
        self.assertEqual(len(set(streams)), len(streams))
        self.assertTrue(set(streams) <= {d["path"] for d in definition["dependencies"]["particles"]})
        self.assertEqual(Path(streams[2]).name, "solar_eclipse.particles")
        particles = (ROOT / "files" / streams[2]).read_bytes()
        cache = json.loads((ROOT / "files/data/hd/texture_desc_cache.json").read_bytes())
        prefix = "data/hd/vfx/textures/solar_eclipse/"
        masks = [d["path"] for d in definition["dependencies"]["textures"] if d["path"].startswith(prefix)]
        self.assertGreaterEqual(len(masks), 14)
        self.assertCountEqual([d["filename"] for d in cache if d["filename"].startswith(prefix)], masks)
        for mask in masks:
            self.assertIn(mask.encode(), particles)
            self.assertTrue((ROOT / "files" / mask).is_file())
