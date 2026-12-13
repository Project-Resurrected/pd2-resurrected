"""Check the native portal sender against the data every peer renders."""
import hashlib
import json
from pathlib import Path
import re
import sys
import unittest

import data_tables

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import pd2_table  # noqa: E402

HEADER = (ROOT / "plugin/core-rules/cosmetic_portal.h").read_text(encoding="utf-8")


def constant(name):
    return int(re.search(rf"constexpr int {name} = (\d+);", HEADER)[1])


class CosmeticPortal(unittest.TestCase):
    def test_cold_portal_registered_in_each_act(self):
        portal = "data/hd/objects/vfx_only/town_portal.json"
        stock = []
        for act in range(1, 6):
            with self.subTest(act=act):
                path = ROOT / f"files/data/hd/global/act_{act}_preload_units.json"
                data = json.loads(path.read_bytes())
                self.assertEqual(data["type"], "UnitDefinitionPreloadFile")
                self.assertEqual([o["filename"] for o in data["objects"]].count(portal), 1)
                self.assertEqual([p["path"] for p in data["dependencies"]["json"]].count(portal), 1)
                self.assertEqual(data["objects"].pop()["filename"], portal)
                self.assertEqual(data["dependencies"]["json"].pop(), {"path": portal})
                stock.append(data)
        # These files replace stock lists. Compare every other field (including order)
        # with the normalized five original CASC definitions without requiring CASC on CI.
        digest = hashlib.sha256(json.dumps(stock, sort_keys=True).encode()).hexdigest()
        self.assertEqual(digest, "f22fbd1a7c6f795e06e6b9b3d2f3e8ea3c17025cdb1f90e25efecdb5966f5445")

    def test_particle_attributes_are_bound_on_each_reading_layer(self):
        # The simulator resolves effect-wide names. D2R's CBVM reads the layer's own
        # attribute table, and a missing ObjectState leaves a null stream on first cast.
        sys.path.insert(0, str(pd2_table.toolkit(ROOT)))
        try:
            from assetkit.formats.hd_particles import ParticleFile
            from assetkit.fx import cbvm, graph
            from assetkit.fx.pfile import PFile
        finally:
            sys.path.pop(0)
        path = ROOT / "files/data/hd/vfx/particles/objects/vfx_only/town_portal/solar_eclipse.particles"
        data = path.read_bytes()
        pf = PFile.read(data)
        scripts = {s.obj + 1: s for s in cbvm.scripts(ParticleFile(data))}
        effect = graph.load(data)
        definition = json.loads((ROOT / "files/data/hd/objects/vfx_only/town_portal.json").read_bytes())
        dependencies = {d["path"] for d in definition["dependencies"]["textures"]}
        textures = {p["string"] for r in effect.renderers for p in r.props.values()
                    if p["type"] == "texture" and p["string"]}
        self.assertFalse(textures - dependencies)
        # The ground waves and light pool must sort behind the dark disk.
        order = [(layer.name, layer.renderers[0].props["Transparent.CameraSortOffset"]["value"])
                 for layer in effect.layers if layer.name.startswith("Eclipse ")]
        shadow, = [offset for name, offset in order if name.endswith(" shadow")]
        ripples = [offset for name, offset in order if name.endswith((" ripple", " wake", " pool"))]
        self.assertEqual(len(ripples), 4)
        self.assertLess(max(ripples), shadow)
        self.assertEqual([(a.name, a.type) for a in effect.attributes], [("ObjectState", "int")])
        for layer in effect.layers:
            bound = {pf.str_field(pf.obj(ref), 0): pf.obj(ref).u32(2)
                     for ref in pf.obj(layer.obj).arr(3)}
            for ref in layer.scripts:
                script = scripts[ref]
                for name, desc in zip(script.ext_names, script.ext_desc):
                    if name and name.startswith("__a_"):
                        self.assertEqual(bound.get(name), desc[1], (layer.name, ref, name))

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
