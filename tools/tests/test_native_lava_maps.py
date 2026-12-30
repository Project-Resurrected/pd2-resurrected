"""Native liquid discovery, cache isolation, linked installs and strict packing. No game data."""
import json
import os
import re
import struct
import subprocess
import sys
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from io import StringIO
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import native_lava_maps as N  # noqa: E402
import native_liquid_lava as lava  # noqa: E402
import pd2_table  # noqa: E402, F401  (put the pinned toolkit on sys.path for individual tests)

PRESETS = [N.preset(m) for m in lava.MAPS]

BIN, RECORDS = N.rec.LOD_DESC, N.rec.RECORDS
MODEL = "hd/env/model/pd2r_lava/lava1/a_lod0.model"


def tree(root: Path, files: dict) -> Path:
    for rel, body in files.items():
        (root / rel).parent.mkdir(parents=True, exist_ok=True)
        (root / rel).write_text(body)
    return root


def read(root: Path) -> dict:
    return {f.relative_to(root).as_posix(): f.read_text() for f in root.rglob("*") if f.is_file()}


def snapshot(root: Path) -> dict:
    return {f.relative_to(root): f.read_bytes() for f in root.rglob("*") if f.is_file()}


class NativeLavaMaps(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        self.records = N.rec.text([{"path": "data/hd/env/model/pd2r25d/x.model"}])
        self.painted = {**dict.fromkeys(PRESETS, "painted"), BIN: "bin"}
        self.source = tree(self.tmp / "source", self.painted)
        self.overlay = tree(self.tmp / "overlay", {
            **dict.fromkeys(PRESETS, "lava"), BIN: "bin+", MODEL: "m", "done": "",
            RECORDS: N.rec.text([{"path": "data/hd/env/model/pd2r25d/x.model"}, {"path": "data/hd/env/model/pd2r_lava/lava1/a.model"}])})

    def test_the_shared_cache_is_never_written_through_a_link(self):
        cache = tree(self.tmp / "cache", {**self.painted, RECORDS: self.records, "hd/env/model/pd2r25d/x_lod0.model": "x"})
        before, mod = read(cache), self.tmp / "mod"
        for rel in (*self.painted, RECORDS):   # every file the step replaces is a hard link into the cache
            (mod / rel).parent.mkdir(parents=True, exist_ok=True)
            os.link(cache / rel, mod / rel)
        if os.name == "nt":   # and the images are a junction, as link_maps.py makes it
            (mod / "hd/env/model").mkdir(parents=True)
            subprocess.run(["cmd", "/c", "mklink", "/J", str(mod / "hd/env/model/pd2r25d"), str(cache / "hd/env/model/pd2r25d")],
                           check=True, capture_output=True)
        self.assertEqual(N.lay(self.overlay, mod), 6)
        self.assertEqual((mod / PRESETS[0]).read_text(), "lava")
        self.assertTrue(N.restore(mod, self.source))
        self.assertEqual(read(cache), before)
        if os.name == "nt":
            with self.assertRaises(ValueError):
                N.put(self.overlay / BIN, mod, "hd/env/model/pd2r25d/x_lod0.model")
            self.assertEqual(read(cache), before)

    def test_restore_gives_the_painted_map_back(self):
        mod = tree(self.tmp / "mod", {**self.painted, RECORDS: self.records})
        before = read(mod)
        self.assertFalse(N.restore(mod, self.source))
        N.lay(self.overlay, mod)
        self.assertNotEqual(read(mod), before)
        self.assertTrue(N.restore(mod, self.source))
        self.assertEqual(read(mod), before)
        self.assertFalse(any((mod / d).exists() for d in N.own("lava")))

    def test_modified_preset_stops_restore_before_any_change(self):
        flow = "hd/env/texture/pd2r_lava/lava5/lava_flow.texture"
        scene = json.dumps({"dependencies": {"textures": [{"path": "data/" + flow}]}})
        tree(self.overlay, {flow: "flow", PRESETS[-1]: scene})
        mod = tree(self.tmp / "mod", {**self.painted, RECORDS: self.records})
        before = read(mod)
        N.lay(self.overlay, mod)
        journal = N.inventory(mod).read_bytes()
        for rel in (PRESETS[-1], BIN, RECORDS):
            with self.subTest(rel=rel):
                original = (mod / rel).read_bytes()
                (mod / rel).write_bytes(original + b"\n")
                changed = read(mod)
                with self.assertRaisesRegex(ValueError, "modified"):
                    N.restore(mod, self.source)
                self.assertEqual(read(mod), changed)
                self.assertEqual(N.inventory(mod).read_bytes(), journal)
                (mod / rel).write_bytes(original)
        # A known painted preset can already be back after an interrupted restore.
        N.put(self.source / PRESETS[0], mod, PRESETS[0])
        self.assertTrue(N.restore(mod, self.source))
        self.assertEqual(read(mod), before)

    def test_restore_uses_previous_modules_and_maps_and_preserves_unowned_files(self):
        pool = N.preset("pool")
        texture = "hd/env/texture/pd2r_water/pool/flow.texture"
        tree(self.source, {pool: "painted"})
        tree(self.overlay, {pool: "water", texture: "flow"})
        mod = tree(self.tmp / "mod", {**self.painted, pool: "painted", RECORDS: self.records, MODEL: "unrelated"})
        before = read(mod)
        liquids = {"lava": lava, "water": SimpleNamespace(MAPS=("pool",))}
        self.assertFalse(N.restore(mod, self.source))
        with self.assertRaisesRegex(ValueError, "already exists"):
            N.lay(self.overlay, mod, liquids)
        self.assertEqual(read(mod), before)
        self.assertFalse(N.inventory(mod).exists())
        (mod / MODEL).unlink()
        del before[MODEL]
        N.lay(self.overlay, mod, liquids)
        self.assertEqual(json.loads(N.inventory(mod).read_text())["modules"], {"lava": list(lava.MAPS), "water": ["pool"]})
        extra = {"hd/env/model/pd2r_lava/lava1/unrelated": "mine", texture: "replaced"}
        tree(mod, extra)
        with mock.patch.object(N, "modules", return_value={"lava": SimpleNamespace(MAPS=("lava1",))}):
            self.assertTrue(N.restore(mod, self.source))
        self.assertEqual(read(mod), {**before, **extra})
        self.assertFalse(N.inventory(mod).exists())

    def test_restore_refuses_a_link_substituted_for_an_output_folder(self):
        mod = tree(self.tmp / "mod", {**self.painted, RECORDS: self.records})
        N.lay(self.overlay, mod)
        folder = (mod / MODEL).parent
        target = self.tmp / "other"
        folder.rename(target)
        if os.name == "nt":
            subprocess.run(["cmd", "/c", "mklink", "/J", str(folder), str(target)], check=True, capture_output=True)
        else:
            folder.symlink_to(target, target_is_directory=True)
        with self.assertRaisesRegex(ValueError, "unsafe native liquid output"):
            N.restore(mod, self.source)
        self.assertEqual((target / "a_lod0.model").read_text(), "m")
        self.assertTrue(N.inventory(mod).exists())

    def legacy_install(self, written):
        """#3645 after the bin and records, with only the first 'written' presets copied."""
        unrelated = {"hd/env/model/pd2r_lava/lava1/rock_1_2_3_lod0.model": "keep",
                     "hd/env/texture/pd2r_lava/lava1/unrelated": "keep"}
        mod = tree(self.tmp / f"mod{written}", {**self.painted, **unrelated})
        (mod / RECORDS).write_bytes(self.records.encode())
        records = json.loads(self.records)["models"]

        def table():
            # One shared LOD block with no meshes, one entry per model.
            rows = [struct.pack("<I24xB3x3I", N.rec.fnv1a(r["path"]), 2, 1, (len(records) - i) * 44 - 36, 5)
                    for i, r in enumerate(records)]
            return struct.pack("<2i", len(rows), 4) + b"".join(rows) + bytes(12)

        (self.source / BIN).write_bytes(table())
        (mod / BIN).write_bytes(table())
        before = snapshot(mod)
        for i, m in enumerate(lava.MAPS):
            prefix = f"hd/env/model/pd2r_lava/{m}/"
            flow = f"hd/env/texture/pd2r_lava/{m}/lava_flow.texture"
            tree(mod, {flow: "flow"})
            models = []
            for name in ("terrain", "lava_0_0"):
                path = prefix + name + "_lod0.model"
                tree(mod, {path: "header" * 20 + "data/" + flow})
                size, crc = N.rec.size_crc(mod / path)
                row = {"path": "data/" + prefix + name + ".model"}
                models.append(row)
                records.append({**row, "lods": [{"file_size": size, "file_crc": crc}]})
            if i < written:
                tree(mod, {N.preset(m): json.dumps({"entities": [{"name": "pd2r_lava_0_0"}], "dependencies": {"models": models}})})
        tree(mod, {RECORDS: N.rec.text(records)})
        (mod / BIN).write_bytes(table())
        return mod, before

    def test_legacy_phlegethon_uses_scene_and_records_not_directory_ownership(self):
        for written in range(4):
            with self.subTest(written=written):
                mod, before = self.legacy_install(written)
                self.assertTrue(N.restore(mod, self.source))
                self.assertEqual(snapshot(mod), before)
                self.assertFalse(N.inventory(mod).exists())

    def test_ambiguous_legacy_install_preserves_all_files(self):
        mod, _ = self.legacy_install(0)
        for rel, replacement in ((BIN, (self.source / BIN).read_bytes()), (PRESETS[1], b"unknown"),
                                 ("hd/env/model/pd2r_lava/lava3/terrain_lod0.model", b"changed")):
            with self.subTest(rel=rel):
                original = (mod / rel).read_bytes()
                (mod / rel).write_bytes(replacement)
                before = snapshot(mod)
                with self.assertRaisesRegex(ValueError, "legacy lava"):
                    N.restore(mod, self.source)
                self.assertEqual(snapshot(mod), before)
                self.assertFalse(N.inventory(mod).exists())
                (mod / rel).write_bytes(original)

    def test_an_interrupted_lay_leaves_nothing_behind_after_a_rerun(self):
        put = N.put
        for good in range(6):     # the step dies after this many files
            mod = tree(self.tmp / f"mod{good}", {**self.painted, RECORDS: self.records})
            before = read(mod)
            calls = iter(range(6))

            def dying(*args):
                if next(calls) == good:
                    raise KeyboardInterrupt
                put(*args)

            with mock.patch.object(N, "put", dying), self.assertRaises(KeyboardInterrupt):
                N.lay(self.overlay, mod)
            with mock.patch.object(N, "modules", return_value={}):
                self.assertTrue(N.restore(mod, self.source))
            self.assertFalse(N.inventory(mod).exists())
            self.assertEqual(read(mod), before)
            N.lay(self.overlay, mod)
            self.assertEqual(read(mod), {k: v for k, v in read(self.overlay).items() if k != "done"})

    def frags_from(self, fits, dll=True):
        """fragments_of with a newer and an older export per map; `fits` names the ones the installed models came from."""
        exports = {m: {self.tmp / age: age for age in ("newer", "older")} for m in lava.MAPS}
        lib = tree(self.tmp / "lib", {"CascLib.dll": ""}) / ("CascLib.dll" if dll else "none.dll")

        def floor(_name, _mod, export):
            if export.name not in fits:
                raise AssertionError("a floor triangle has no tile")
            return mock.Mock()

        def build(out, _mod, _game, _slug, _module, _rows, chosen):
            tree(out, {"from": " ".join(e.name for e in chosen.values())})

        with mock.patch.object(N, "inputs", return_value=({}, exports)), mock.patch.object(N, "key_of", return_value="k"), \
                mock.patch.object(N, "CACHE", self.tmp / "cache"), mock.patch.object(N, "build", build), \
                mock.patch("native_lava.Floor", floor), mock.patch.dict(os.environ, MODKIT_CASCLIB=str(lib)):
            return (N.fragments_of(self.tmp, self.tmp, self.tmp, "lava", lava) / "from").read_text()

    def test_a_newer_export_that_does_not_fit_is_passed_over(self):
        self.assertEqual(self.frags_from({"older"}), "older older older")
        self.assertEqual(self.frags_from({}, dll=False), "older older older")      # cached older choice still works without CascLib
        self.assertEqual(self.frags_from({"newer", "older"}), "newer newer newer")

    def test_only_the_referenced_floor_texture_header_affects_a_hit(self):
        model = "hd/env/model/pd2r25d/m/lava1/rock_1_0_0"
        tex = "hd/env/texture/pd2r25d/wallsprite/m/alias_floor0_alb.texture"
        scene = {"dependencies": {"models": [{"path": f"data/{model}.model"}]}}
        mod = tree(self.tmp / "mod", {PRESETS[0]: json.dumps(scene), model + "_lod0.model": "data/" + tex + "\0"})
        header = bytes(8) + (1024).to_bytes(4, "little") + (512).to_bytes(4, "little")
        rows = {"lava1": {"name": "map.ds1", "dt1": []}}
        with mock.patch("cosmetics_art.renderer", return_value=b"r"):
            def key():
                return N.key_of(mod, self.tmp, self.tmp, lava, rows)

            tree(mod, {tex: ""})
            (mod / tex).write_bytes(header + b"image")
            original = key()
            (mod / tex).write_bytes(header + b"other pixels")
            self.assertEqual(key(), original)
            (mod / tex).write_bytes(header[:12] + (256).to_bytes(4, "little"))
            self.assertNotEqual(key(), original)
            (mod / tex).write_bytes(header[:12])
            with self.assertRaisesRegex(N.Missing, "header"):
                key()
            (mod / tex).unlink()
            with self.assertRaisesRegex(N.Missing, "geometry"):
                key()

    def test_no_fitting_export_or_no_casclib_is_a_missing_input(self):
        with self.assertRaisesRegex(N.Missing, "fits the installed lava1, lava3, lava5"):
            self.frags_from({})
        with self.assertRaisesRegex(N.Missing, "no CascLib"):
            self.frags_from({"newer"}, dll=False)

    def test_single_page_default_does_not_require_lava(self):
        exports = {"m": [self.tmp]}
        with mock.patch("native_lava.Floor", return_value=mock.Mock(**{"lava_cells.side_effect": SystemExit})):
            self.assertEqual(N.fitting(self.tmp, exports), {"m": self.tmp})
            with self.assertRaises(N.Missing):
                N.fitting(self.tmp, exports, lava.fits)
            tree(self.tmp, {"m_x1_floor_atlas.json": "{}"})
            with self.assertRaises(N.Missing):
                N.fitting(self.tmp, exports)

    def test_the_lava_module_is_found_and_its_key_ignores_other_modules(self):
        self.assertEqual(N.modules()["lava"].MAPS, ("lava1", "lava3", "lava5"))
        import cosmetics_art as art
        with mock.patch.object(art, "renderer", return_value=b"r"):
            keyed = []
            real = art.digest
            with mock.patch.object(art, "digest", lambda files, *p, base: keyed.extend(files) or real(files, *p, base=base)):
                N.key_of(self.tmp, self.tmp, self.tmp, lava, {})
        names = {f.name for f in keyed}
        self.assertEqual({n for n in names if n.startswith("native_liquid_")}, {"native_liquid_lava.py"})
        for name in names:   # no native helper a keyed file imports is left out
            for dep in re.findall(r"^\s*(?:from|import) (native_\w+)", (N.TOOLS / name).read_text("utf-8"), re.M):
                self.assertIn(dep + ".py", names, name)

    def test_modules_that_name_a_map_twice_or_badly_are_refused(self):
        with mock.patch.object(N, "TOOLS", self.tmp):
            tree(self.tmp, {"native_liquid_a.py": "MAPS = ('taken',)\ndef build(context): pass"})
            for bad in ((), ["a"], ("../a",), ("a", "a"), ("taken",), (1,)):
                tree(self.tmp, {"native_liquid_b.py": f"MAPS = {bad!r}\ndef build(context): pass"})
                with self.assertRaises(ValueError):
                    N.modules()

    def test_second_page_and_original_geometry_belong_to_their_module_only(self):
        import pd2_25d_install as install
        tools = tree(self.tmp / "tools", {**dict.fromkeys(N.SHARED, ""), "native_liquid_pool.py": ""})
        original = tools / "original.ds1"
        original.write_bytes(b"first")
        mod = tree(self.tmp / "mod", {N.preset("pool"): '{"dependencies":{"models":[]}}'})
        for folder in install.IMAGES:
            (mod / folder).mkdir(parents=True)
        pages = {f"pool{x}_floor_atlas{ext}": "same" for x in ("", "_x1") for ext in (".json", ".png")}
        newer, older = [tree(self.tmp / age, pages) for age in ("newer", "older")]
        second = "pool_x1_floor_atlas.json"
        (newer / second).write_text("wrong UVs")
        liquid = SimpleNamespace(__file__=tools / "native_liquid_pool.py", MAPS=("pool",), extra_inputs=lambda m: [original],
                                 fits=lambda m, mod, export: (export / second).read_text() == "same")
        with mock.patch.object(N, "TOOLS", tools), mock.patch.object(N, "CACHE", self.tmp / "cache"), \
                mock.patch.object(install, "maps", return_value=[{"name": "pool.ds1", "dt1": []}]), \
                mock.patch("pd2_art_gen.exports_of", return_value=[newer, older]), mock.patch("cosmetics_art.renderer", return_value=b"r"), \
                mock.patch.object(N, "casclib"), mock.patch.object(N, "build") as build:
            def cached():
                return N.fragments_of(mod, self.tmp, self.tmp, "pool", liquid)

            first = cached()
            self.assertEqual(build.call_args.args[-1], {"pool": older})
            tree(tools, {"native_liquid_other.py": "new module"})
            self.assertEqual(cached(), first)
            build.assert_called_once()
            # The old fitting export and its cache entry remain when a second matching export appears.
            (newer / second).write_text("same")
            (newer / "pool_x1_floor_atlas.png").write_bytes(b"repainted")
            painted = cached()
            self.assertNotEqual(painted, first)
            self.assertEqual(build.call_args.args[-1], {"pool": newer})
            with mock.patch.object(N, "CACHE", self.tmp / "cold"):
                self.assertEqual(cached().name, painted.name)
                self.assertEqual(build.call_args.args[-1], {"pool": newer})
            original.write_bytes(b"changed")
            self.assertNotEqual(cached(), painted)
            (older / second).write_text("wrong UVs")
            (newer / second).write_text("wrong UVs")
            with self.assertRaisesRegex(N.Missing, "fits the installed pool"):
                cached()
            original.unlink()
            with self.assertRaisesRegex(N.Missing, "geometry"):
                cached()

    def test_a_fragment_outside_the_modules_folders_is_refused(self):
        def module(rel):
            def make(context):
                if rel:
                    tree(context.out / "f", {"data/" + rel: "x"})
                return [context.out / "f"]
            return SimpleNamespace(MAPS=("lava1",), build=make)

        storage = mock.patch.dict(sys.modules, {"modkit": mock.Mock(), "modkit.casc": mock.Mock()})
        for i, rel in enumerate(("hd/env/model/pd2r25d/x.model", None)):
            with storage, self.assertRaisesRegex(RuntimeError, "must be below"):
                N.build(tree(self.tmp / f"out{i}", {"k": ""}), self.tmp, self.tmp, "water", module(rel), {"lava1": {"dt1": []}},
                        {"lava1": self.tmp})
        out = tree(self.tmp / "good", {"k": ""})
        with storage:
            N.build(out, self.tmp, self.tmp, "water", module("hd/env/model/pd2r_water/a.model"), {"lava1": {"dt1": []}},
                    {"lava1": self.tmp})
        self.assertEqual(json.loads((out / "fragments.json").read_text()), {"lava1": {"dirs": ["lava1/f"], "limit": 6000}})

    def test_one_modules_missing_input_leaves_the_others_their_liquid(self):
        mod = tree(self.tmp / "mod", self.painted)
        game = tree(self.tmp / "game", {".build.info": ""})
        found = {"lava": lava, "water": SimpleNamespace(MAPS=("pool",))}

        def fragments(_mod, _game, _toolkit, slug, _module):
            if slug == "water":
                raise N.Missing("no export of pool")
            return slug

        for require, code, laid in ((False, 0, 1), (True, 1, 0)):
            with mock.patch.object(N, "modules", return_value=found), mock.patch.object(N, "fragments_of", fragments), \
                    mock.patch.object(N, "restore"), mock.patch.object(N, "overlay_of", return_value=self.overlay) as merged, \
                    mock.patch.object(N, "lay", return_value=1), mock.patch("cosmetics_art.prune"), mock.patch.dict(os.environ), \
                    redirect_stdout(StringIO()), redirect_stderr(StringIO()):
                self.assertEqual(N.main([str(mod), "--game", str(game)] + ["--require"] * require), code)
            self.assertEqual(merged.call_count, laid)
            if laid:
                self.assertEqual(merged.call_args.args[2], ["lava"])

    def test_strict_pack_and_install_use_the_same_overlay_and_restore_both_modules(self):
        from assetkit.view import casc

        game = tree(self.tmp / "game", {".build.info": "build", "lib": ""})
        maps = (*lava.MAPS, "pool")
        scene = json.dumps({"entities": [], "terrain": {}, "dependencies": dict.fromkeys(("models", "textures", "particles", "physics"), [])})
        painted = {**dict.fromkeys(map(N.preset, maps), scene), BIN: "\0" * 8, RECORDS: self.records, N.preset("dry"): "untouched"}
        source = tree(self.tmp / "source", painted)
        install_data = tree(self.tmp / "install", painted)
        pack = tree(self.tmp / "out/data", painted)
        exports = {m: {self.tmp / m: m} for m in maps}
        rows = {m: {"name": m + ".ds1", "dt1": []} for m in maps}
        calls = {m: [] for m in lava.MAPS}

        def fragment(folder, m, slug):
            tree(folder, {"frag.json": json.dumps({"map": m, "add": [{"id": 1, "name": m, "components": []}]}),
                          f"data/hd/env/texture/pd2r_{slug}/{m}.texture": m})
            return [folder]

        def run(cmd, **kwargs):
            script, *args = cmd[1:]
            m = args[args.index("--map") + 1]
            out = Path(args[args.index("--out") + 1])
            calls[m].append(Path(script).name)
            self.assertEqual(args[-6:], ["--map", m, "--mod", str(install_data), "--export", str(self.tmp / m)])
            if out.name == "surface":
                fragment(out, m, "lava")
            else:
                self.assertEqual(args[:2], ["--surface", str(out.parent / "surface")])
                self.assertEqual(args[4:6], ["--budget", "6000"])
                tree(out, {"frag.json": json.dumps({"map": m, "add": [{"id": 2, "name": "dress", "components": []}]})})
            return SimpleNamespace(returncode=0)

        water = SimpleNamespace(MAPS=("pool",), __file__=lava.__file__, fits=lambda *args: True,
                                build=lambda c: fragment(c.out / "water", c.map, "water"))
        found = {"lava": lava, "water": water}
        with mock.patch.object(N, "modules", return_value=found), mock.patch.object(N, "CACHE", self.tmp / "cache"), \
                mock.patch.object(N, "inputs", side_effect=lambda mod, names: ({m: rows[m] for m in names}, {m: exports[m] for m in names})), \
                mock.patch("native_lava.Floor"), mock.patch("modkit.casc.Storage"), mock.patch.object(casc, "from_site") as stock, \
                mock.patch.object(N.subprocess, "run", run), mock.patch.dict(os.environ, MODKIT_CASCLIB=str(game / "lib")), \
                redirect_stdout(StringIO()):
            self.assertEqual(N.main([str(install_data), "--game", str(game)]), 0)
            for m in lava.MAPS:
                self.assertEqual(calls[m], ["native_lava.py", "native_lava_dress.py"])
                scene = json.loads((install_data / N.preset(m)).read_text())
                self.assertEqual([e["name"] for e in scene["entities"]], [m, "dress"])
            self.assertEqual(json.loads((install_data / N.preset("pool")).read_text())["entities"][0]["name"], "pool")
            self.assertEqual((install_data / N.preset("dry")).read_text(), "untouched")
            os.environ["MODKIT_CASCLIB"] = str(game / "missing")
            self.assertEqual(N.main([str(pack), "--game", str(game), "--require"]), 0)
            stock.assert_called_once()
            self.assertEqual(read(pack), read(install_data))
            self.assertTrue(N.restore(install_data, source))
            self.assertEqual(read(install_data), painted)

    def test_only_explicit_already_oversized_layouts_get_the_extra_entities(self):
        code = """MAPS = ('large', 'normal', 'other')
ENTITY_LIMITS = {'large': 6200, 'normal': 6200}
def build(context):
    d = context.out / 'data/hd/env/texture/pd2r_pool'
    d.mkdir(parents=True)
    (d / 'budget').write_text(str(context.max_entities))
    return [context.out]
"""
        with mock.patch.object(N, "TOOLS", self.tmp):
            for bad in ("6201", "6200.5"):
                tree(self.tmp, {"native_liquid_pool.py": code.replace("6200", bad)})
                with self.assertRaisesRegex(ValueError, "ENTITY_LIMITS"):
                    N.modules()
            tree(self.tmp, {"native_liquid_pool.py": code})
            module = N.modules()["pool"]
        mod = tree(self.tmp / "mod", {N.preset(m): json.dumps({"entities": [0] * n})
                                      for m, n in zip(module.MAPS, (6151, 6000, 6001))})
        out = self.tmp / "out"
        out.mkdir()
        with mock.patch("modkit.casc.Storage"):
            N.build(out, mod, self.tmp, "pool", module, dict.fromkeys(module.MAPS, {"dt1": []}), dict.fromkeys(module.MAPS, self.tmp))
        manifest = json.loads((out / "fragments.json").read_text())
        for m, limit in zip(module.MAPS, (6200, 6000, 6000)):
            self.assertEqual((out / m / "data/hd/env/texture/pd2r_pool/budget").read_text(), str(limit))
            self.assertEqual(manifest[m]["limit"], limit)

    def test_caps_apply_to_every_module_before_lay(self):
        from assetkit.view import casc
        for limit, count, size in ((6000, 6001, 1), (6200, 6200, 7_000_000), (6200, 6201, 1), (6200, 1, 7_000_001)):
            out = tree(self.tmp / "out", {N.preset("pool"): "x" * size})
            with mock.patch.object(N, "casclib"), mock.patch.object(casc, "from_site"), mock.patch.dict(os.environ), \
                    mock.patch("native_lava_overlay.merge", return_value={"entities": count, "new_models": 0}), \
                    redirect_stdout(StringIO()):
                if count == limit:
                    N.merge(out, self.tmp, self.tmp, {"pool": ([], limit)})
                else:
                    with self.assertRaisesRegex(RuntimeError, f"pool's preset is over {limit}"):
                        N.merge(out, self.tmp, self.tmp, {"pool": ([], limit)})

    def test_a_missing_input_keeps_the_paint_but_stops_a_release(self):
        mod = tree(self.tmp / "mod", self.painted)
        game = tree(self.tmp / "game", {".build.info": ""})
        no_export = mock.patch.object(N, "inputs", side_effect=N.Missing("no export of lava1"))
        for folder, inputs in ((self.tmp / "no-game", mock.patch.object(N, "inputs")), (game, no_export)):
            args = [str(mod), "--game", str(folder)]
            with inputs, mock.patch.dict(os.environ), redirect_stdout(StringIO()) as out, redirect_stderr(StringIO()) as err:
                self.assertEqual(N.main(args), 0)
                self.assertEqual(N.main([*args, "--require"]), 1)
            self.assertIn("the painted liquid stays", out.getvalue())
            self.assertIn("a release needs it", err.getvalue())
        self.assertEqual(read(mod), self.painted)

    def test_install_and_release_run_the_step(self):
        repo = Path(__file__).resolve().parents[2]
        install = (repo / "tools/install.ps1").read_text("utf-8")
        self.assertLess(install.index("tools\\link_maps.py"), install.index("tools\\native_lava_maps.py"))
        release = (repo / ".github/workflows/release.yml").read_text("utf-8")
        step = next(line for line in release.splitlines() if "tools/native_lava_maps.py" in line)
        self.assertIn("--require", step)
        self.assertLess(release.index("mirror_base_bank.py"), release.index(step))
        self.assertLess(release.index(step), release.index("release\\stage.py"))


if __name__ == "__main__":
    unittest.main()
