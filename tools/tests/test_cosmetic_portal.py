"""Check the native portal sender against the data every peer renders."""
import hashlib
import json
from pathlib import Path
import re
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import data_tables

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import archangels_wake as wake  # noqa: E402
import solar_eclipse as eclipse  # noqa: E402

HEADER = "".join((ROOT / f).read_text(encoding="utf-8") for f in (
    "plugin/core-rules/cosmetics/portal.h", "plugin/common/portal_state.h"))
FOLDER = "data/hd/vfx/particles/objects/vfx_only/town_portal/"
BLUE = FOLDER + "vfx_town_portal_NewStuff.particles"
GOLD = FOLDER + "vfx_town_portal_chronicle.particles"
RED = FOLDER + "vfx_town_portal_NewStuff_NewRed.particles"
PERMANENT = FOLDER + "vfx_town_portal_NewStuff_RedVersion.particles"
ECLIPSE = FOLDER + "vfx_solar_eclipse.particles"
DEFINITION = ROOT / "files/data/hd/objects/vfx_only/town_portal.json"
PERMANENT_DEFINITION = DEFINITION.with_name("portal_permanent.json")
INVADER = FOLDER + "vfx_invader_portal_black.particles"
WAKE = FOLDER + "vfx_town_portal.particles"
# CASC data:data/hd/objects/vfx_only/portal_permanent.json on 3.4.95032, which is already compact JSON
STOCK_PERMANENT_95032 = "303b5485e07c262a9d20a5e79e905358d10e8236f6b76acab416d462727c1178"


def constant(name):
    return int(re.search(rf"constexpr int {name} = (\d+);", HEADER)[1])


class CosmeticPortal(unittest.TestCase):
    def test_qualification_requires_the_audited_build_and_both_hashes(self):
        self.assertEqual(set(eclipse.STOCK_EFFECTS), {"93847", "95032"})
        self.assertEqual(len(set(eclipse.STOCK_EFFECTS.values())), 2)
        # Synthetic inputs keep the stock assets and CascLib out of hosted tests.
        effects = {"93847": b"first", "95032": b"second"}
        hashes = {key: hashlib.sha256(value).hexdigest() for key, value in effects.items()}
        with patch.object(eclipse, "STOCK_EFFECTS", hashes), patch.object(
                eclipse, "STOCK_DEFINITION", hashlib.sha256(b"stock").hexdigest()):
            for build, data in effects.items():
                eclipse.qualify(build, data, b"stock")
            for build, data, definition in [("future", b"first", b"stock"), ("93847", b"second", b"stock"),
                                            ("95032", b"changed", b"stock"), ("95032", b"second", b"changed")]:
                with self.subTest(build=build, data=data), self.assertRaises(ValueError):
                    eclipse.qualify(build, data, definition)

    def test_no_other_portal_claims_the_retained_path(self):
        with self.assertRaises(ValueError):
            eclipse.check_consumer("other.json", WAKE.upper().replace("/", "\\").encode())
        with self.assertRaises(ValueError):
            eclipse.check_consumer("child.particles", b"\x00vfx_town_portal.particles\x00")
        with self.assertRaises(ValueError):
            eclipse.check_consumer("other.json", WAKE.encode("utf-16le"))
        found = []
        for path in (ROOT / "files/data/hd").rglob("*"):
            if path.suffix.lower() not in (".json", ".particles"):
                continue
            relative = path.relative_to(ROOT / "files").as_posix()
            if relative.lower() == WAKE:
                found.append(relative)
            self.assertNotIn(relative.lower(), (FOLDER + "solar_eclipse.particles",
                                                 FOLDER + "vfx_archangels_wake.particles"))
            # Both portals need the same startup-loaded handle on first translation.
            if path not in (DEFINITION, PERMANENT_DEFINITION):
                eclipse.check_consumer(relative, path.read_bytes())
        self.assertEqual(found, [WAKE])

    def test_wake_uses_the_retained_particle_on_first_translation(self):
        self.assertEqual(wake.OUTPUT, ROOT / "files" / WAKE)
        self.assertEqual(eclipse.OUTPUT, ROOT / "files" / ECLIPSE)
        for path in (DEFINITION, PERMANENT_DEFINITION):
            unit = json.loads(path.read_bytes())
            root = next(e for e in unit["entities"] if e["name"] == "entity_root")
            streams, = [c["vfx"] for c in root["components"] if c["type"] == "VfxVariantComponent"]
            self.assertEqual(streams[constant("WakeVariant")]["filename"], WAKE)
            self.assertEqual(streams[constant("RetiredVariant")]["filename"], ECLIPSE)
            # Only the Wake stream and its dependency can claim the retained path.
            self.assertEqual([p["path"] for p in unit["dependencies"]["particles"]].count(WAKE), 1)
            self.assertEqual(path.read_bytes().lower().count(b"vfx_town_portal.particles"), 2)
            masks = {t["path"] for t in unit["dependencies"]["textures"] if t["path"].startswith(wake.MASK)}
            self.assertEqual(masks, {wake.MASK + layer[0] + ".texture" for layer in wake.layers()})

    def test_other_portals_keep_their_stock_effects(self):
        objects = json.loads((DEFINITION.parent.parent / "objects.json").read_bytes())
        native = ("cain_portal", "guild_portal", "permanent_portal_2",
                  "really_the_last_portal", "not_kidding_last_portal")
        overrides = {"xactportal_gold": GOLD, "xactportal_red": RED, "zharportal_red": RED}
        for name in ("town_portal", *native, *overrides):
            self.assertEqual(objects[name]["asset_path"], "vfx_only")
        for name in native:
            self.assertFalse(DEFINITION.with_name(name + ".json").exists(), name)
        for filename in (BLUE, GOLD, RED, PERMANENT):
            self.assertFalse((ROOT / "files" / filename).exists(), filename)
        for name, expected in overrides.items():
            obj = json.loads(DEFINITION.with_name(name + ".json").read_bytes())
            self.assertEqual(obj["dependencies"]["particles"], [{"path": expected}])
            self.assertIn(expected, [c.get("filename") for e in obj["entities"] for c in e["components"]])

    def test_map_entrance_variants_extend_the_stock_red_portal(self):
        # #3523: object 60 keeps its stock definition. Only the appended variant list, read for a recorded map
        # entrance, differs, in town_portal.json's index space.
        definition = json.loads(PERMANENT_DEFINITION.read_bytes())
        root = next(e for e in definition["entities"] if e["name"] == "entity_root")
        variants = [c for c in root["components"] if c["type"] == "VfxVariantComponent"]
        self.assertEqual(len(variants), 1)
        streams = [v["filename"] for v in variants[0]["vfx"]]
        self.assertEqual(len(streams), constant("VariantCount"))
        self.assertEqual(streams, [RED, GOLD, ECLIPSE, INVADER, WAKE])
        self.assertEqual(streams.index(INVADER), constant("InvaderVariant"))
        self.assertEqual(streams.index(WAKE), constant("WakeVariant"))
        entrance = (ROOT / "plugin/core-events/maps/entrance_look.h").read_text(encoding="utf-8")
        self.assertIn(f"constexpr int Variants = {len(streams)};", entrance)
        self.assertIn(f"constexpr int Gold = {streams.index(GOLD)}, Retired = {streams.index(ECLIPSE)}, "
                      f"Invader = {streams.index(INVADER)}, Wake = {streams.index(WAKE)};", entrance)
        self.assertEqual([c["filename"] for c in root["components"] if c["type"] == "VfxDefinitionComponent"], [RED])
        self.assertEqual([d["path"] for d in definition["dependencies"]["particles"]], [RED, GOLD, ECLIPSE, INVADER, WAKE])
        # the Angelic and Wake effects' textures, as town_portal.json lists them
        town = [d["path"] for d in json.loads(DEFINITION.read_bytes())["dependencies"]["textures"]]
        textures = [d["path"] for d in definition["dependencies"]["textures"]]
        self.assertEqual(textures[1:], [t for t in town if t.startswith(("data/hd/vfx/textures/solar_eclipse/", wake.MASK))
                                        or t == "data/hd/vfx/textures/default/White.texture"])
        root["components"].remove(variants[0])
        del definition["dependencies"]["particles"][1:]
        del definition["dependencies"]["textures"][1:]
        original = json.dumps(definition, separators=(",", ":")).encode()
        self.assertEqual(hashlib.sha256(original).hexdigest(), STOCK_PERMANENT_95032)

    def test_generator_reproduces_committed_data_without_casc(self):
        # Remove only the appended entries. The digest covers every stock field,
        # including the root, ordering, names, flags and stock texture dependencies.
        stock = json.loads(DEFINITION.read_bytes())
        root = next(e for e in stock["entities"] if e["name"] == "entity_root")
        del next(c["vfx"] for c in root["components"] if c["type"] == "VfxVariantComponent")[2:]
        del stock["dependencies"]["particles"][2:]
        del stock["dependencies"]["textures"][2:]
        original = json.dumps(stock, separators=(",", ":")).encode()
        self.assertEqual(hashlib.sha256(original).hexdigest(), eclipse.STOCK_DEFINITION)
        graph = eclipse.particles()
        self.assertEqual(graph, (ROOT / "files" / ECLIPSE).read_bytes())
        self.assertEqual(wake.bind(eclipse.bind(original, graph), wake.particles()), DEFINITION.read_bytes())
        with TemporaryDirectory() as temp:
            data = Path(temp)
            cache = Path("hd/texture_desc_cache.json")
            (data / "hd").mkdir()
            (data / cache).write_bytes((eclipse.DATA / cache).read_bytes())
            eclipse.write_masks(data)
            for path in data.rglob("*"):
                if path.is_file():
                    self.assertEqual(path.read_bytes(), (eclipse.DATA / path.relative_to(data)).read_bytes(), str(path))

    def test_particle_attributes_are_bound_on_each_reading_layer(self):
        # The simulator resolves effect-wide names. D2R's CBVM reads the layer's own
        # attribute table, and a missing ObjectState leaves a null stream on first cast.
        from assetkit.formats.hd_particles import ParticleFile
        from assetkit.fx import cbvm, graph
        from assetkit.fx.pfile import PFile
        path = ROOT / "files" / ECLIPSE
        data = path.read_bytes()
        # Check the committed solar_eclipse.py output, including its layer attribute bindings.
        pf = PFile.read(data)
        scripts = {s.obj + 1: s for s in cbvm.scripts(ParticleFile(data))}
        effect = graph.load(data)
        definition = json.loads(DEFINITION.read_bytes())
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
        definition = json.loads(DEFINITION.read_bytes())
        root = next(e for e in definition["entities"] if e["name"] == "entity_root")
        variants = next(c["vfx"] for c in root["components"] if c["type"] == "VfxVariantComponent")
        streams = [v["filename"] for v in variants]
        self.assertEqual(len(streams), constant("VariantCount"))
        invader = FOLDER + "vfx_invader_portal_black.particles"
        self.assertTrue((ROOT / "files" / invader).is_file())
        self.assertEqual(streams, [BLUE, GOLD, ECLIPSE, invader, WAKE])
        self.assertEqual([d["path"] for d in definition["dependencies"]["particles"]], [GOLD, BLUE, ECLIPSE, invader, WAKE])
        self.assertEqual([c["filename"] for c in root["components"] if c["type"] == "VfxDefinitionComponent"], [BLUE])
        particles = (ROOT / "files" / streams[2]).read_bytes()
        cache = json.loads((ROOT / "files/data/hd/texture_desc_cache.json").read_bytes())
        prefix = "data/hd/vfx/textures/solar_eclipse/"
        masks = [d["path"] for d in definition["dependencies"]["textures"] if d["path"].startswith(prefix)]
        self.assertGreaterEqual(len(masks), 14)
        self.assertCountEqual([d["filename"] for d in cache if d["filename"].startswith(prefix)], masks)
        for mask in masks:
            self.assertIn(mask.encode(), particles)
            self.assertTrue((ROOT / "files" / mask).is_file())
