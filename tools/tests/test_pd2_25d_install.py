"""pd2_25d_install (#2418): only images leave the build unchecked, and laying them keeps files/data in step."""
import json
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import pd2_25d_install as I  # noqa: E402
from moved_25d_keys import ds1  # noqa: E402


def put(root: Path, files: dict):
    for rel, data in files.items():
        (root / rel).parent.mkdir(parents=True, exist_ok=True)
        (root / rel).write_bytes(data)


def table(*rows) -> bytes:
    return ("\r\n".join("\t".join(r) for r in rows) + "\r\n").encode()


class CheckTests(unittest.TestCase):
    def test_images_pass_and_every_other_file_must_equal_git(self):
        with tempfile.TemporaryDirectory() as tmp:
            built, data, keep = Path(tmp) / "built", Path(tmp) / "data", Path(tmp) / "keep"
            put(built, {"hd/env/model/pd2r25d/a.model": b"m", "hd/env/preset/pd2r25d/x.json": b"{}"})
            put(data, {"hd/env/preset/pd2r25d/x.json": b"{}"})
            self.assertEqual(I.check_against_git(built, data, keep), ["hd/env/model/pd2r25d/a.model"])
            put(built, {"hd/env/preset/pd2r25d/x.json": b"{1}", "hd/env/vis/new.json": b"{}"})
            with self.assertRaises(SystemExit) as e:
                I.check_against_git(built, data, keep)
            self.assertIn("x.json: differs", str(e.exception))
            self.assertIn("new.json: built, but not in files/data", str(e.exception))
            self.assertEqual((keep / "hd/env/preset/pd2r25d/x.json").read_bytes(), b"{1}")


class LayTests(unittest.TestCase):
    def test_copies_changed_keeps_equal_and_removes_stale_images(self):
        with tempfile.TemporaryDirectory() as tmp:
            out, data = Path(tmp) / "out", Path(tmp) / "data"
            put(out, {"hd/env/model/pd2r25d/a.model": b"new", "hd/env/texture/pd2r25d/t.texture": b"same", ".done": b"k"})
            put(data, {"hd/env/model/pd2r25d/a.model": b"old", "hd/env/texture/pd2r25d/t.texture": b"same",
                       "hd/env/model/pd2r25d/stale.model": b"x", "hd/env/preset/keep.json": b"{}"})
            self.assertEqual(I.lay(out, data), (1, 1, 1))
            self.assertEqual((data / "hd/env/model/pd2r25d/a.model").read_bytes(), b"new")
            self.assertFalse((data / "hd/env/model/pd2r25d/stale.model").exists())
            self.assertTrue((data / "hd/env/preset/keep.json").exists())   # outside IMAGES: never touched
            self.assertFalse((data / ".done").exists())


class NamesTests(unittest.TestCase):
    def test_mxl_copy_writes_our_names_and_the_maps_come_from_the_tables(self):
        with tempfile.TemporaryDirectory() as tmp:
            mxl, view = Path(tmp) / "mxl", Path(tmp) / "view"
            put(mxl, {"tools/a.py": b'M = "data/hd/env/model/mxl/wallsprite/%s"; P = "mxl2012_classic_"; X = "mxl2012-art"',
                      "tools/maps_upscale.py": b"keep"})
            got = I.pd2r_names(mxl, view)
            self.assertEqual((got / "tools/a.py").read_bytes(),
                             b'M = "data/hd/env/model/pd2r25d/wallsprite/%s"; P = "pd2r25d_"; X = "mxl2012-art"')
            self.assertEqual((got / "tools/maps_upscale.py").read_bytes(), b"keep")
            self.assertFalse((got / I.S.REV_FILE).exists())   # no commit known: none recorded
            rev = "71a840313da4530f2bc4bf92b6513706fcf2364d"
            (mxl / ".done").write_text(I.MXL_ZIP)
            self.assertEqual(I.pd2r_names(mxl, view), view)   # an older copy of the same tools gets its commit
            self.assertEqual(I.S.mxl_rev(view), rev)
            other = Path(tmp) / "other"
            I.pd2r_names(mxl, other)
            self.assertEqual(I.S.mxl_rev(other), rev)
            (mxl / "tools/a.py").write_bytes(b"changed")
            (other / I.S.REV_FILE).unlink()
            I.pd2r_names(mxl, other)   # its tools are not these: no commit recorded
            self.assertEqual(I.S.mxl_rev(other), "unknown")
        found = I.maps(I.ROOT / "files" / "data")
        self.assertTrue(found and all(m["biome"] and m["stock_level"] for m in found))
        self.assertTrue(all((I.ROOT / "files/data/global/tiles" / m["name"]).is_file() for m in found))


class MapsTests(unittest.TestCase):
    def test_pd2_only_type_takes_its_biome_and_the_stock_level_of_its_like_type(self):
        def table(*rows):
            return ("\r\n".join("\t".join(r) for r in rows) + "\r\n").encode()
        with tempfile.TemporaryDirectory() as tmp:
            data = Path(tmp)
            put(data, {
                "global/tiles/pd2r25d/d.ds1": b"x",
                "global/excel/levels.txt": table(("Id", "Pal", "LevelType"), ("14", "1", "14"), ("15", "1", "28"), ("16", "1", "30"), ("17", "1", "34"), ("18", "1", "31"), ("19", "1", "25"), ("20", "1", "29"), ("21", "1", "27"), ("300", "1", "42")),
                "global/excel/lvlprest.txt": table(("LevelId", "Files", "File1", "Dt1Mask"), ("300", "1", "pd2r25d/d.ds1", "1")),
                "global/excel/lvltypes.txt": table(("Id", "File 1"), ("42", "ACT2/Palace/harem.dt1")),
            })
            old = I.FIRST_MOD_LEVEL
            I.FIRST_MOD_LEVEL = 170
            try:
                (m,) = I.maps(data)
            finally:
                I.FIRST_MOD_LEVEL = old
            self.assertEqual((m["biome"], m["stock_level"]), ("act2_palace", 14))


class MapKeyTests(unittest.TestCase):
    """#3629: only what can change a map's image or light moves a key. Two maps, A (level 300) and B (301)."""
    LV = ("Id", "Pal", "LevelType", "MonDen", "Intensity", "Red", "Green", "Blue")
    PR = ("LevelId", "Files", "File1", "Dt1Mask")
    D2R = {"data/global/excel/objpreset.txt": "1", "data/global/tiles/ACT4/Lava/lavay.dt1": "2", "filelist.txt": "3",
           I.OBJECT_IDS: {"4 7": "50", "4 8": "51"}}

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.data, lamps = Path(tmp.name) / "data", Path(tmp.name) / "lamps"
        self.lamps = lamps
        for patch in (mock.patch.object(I, "LAMPS", lamps), mock.patch.object(I, "MOVED", {}), mock.patch.object(I, "STOCK_LIKE", {})):
            patch.start()
            self.addCleanup(patch.stop)
        put(lamps, {"monstats.txt": table(("Id", "hcIdx", "MonStatsEx"), ("lamp", "5", "lampx"), ("other", "6", "otherx")),
                    "monstats2.txt": table(("Id", "Light"), ("lampx", "9"), ("otherx", "9")),
                    "objects.txt": table(("Id", "Lit0"), ("50", "9"), ("51", "9"), ("52", "9"))})
        put(self.data, {"global/tiles/pd2r25d/a.ds1": ds1((2, 7), (1, 5)), "global/tiles/pd2r25d/b.ds1": ds1((2, 8)),
                        "global/tiles/PD2assets/Sub/a.dt1": b"a", "global/tiles/PD2assets/b.dt1": b"b",
                        "global/excel/levels.txt": table(self.LV, ("104", "3", "28", "1", "9", "9", "9", "9"),
                                                         ("300", "3", "28", "1", "100", "9", "9", "9"),
                                                         ("301", "3", "28", "1", "100", "9", "9", "9")),
                        "global/excel/lvlprest.txt": table(self.PR, ("300", "1", "pd2r25d/a.ds1", "3"),
                                                           ("301", "1", "pd2r25d/b.ds1", "5")),
                        "global/excel/lvltypes.txt": table(("Id", "File 1", "File 2", "File 3"),
                                                           ("28", "ACT4/Lava/lavay.dt1", "PD2assets/Sub/a.dt1", "PD2assets/b.dt1"))})
        for t in ("skills", "missiles", "monstats", "monstats2", "states", "overlay", "itemtypes", "objects", "objpreset",
                  "monpreset", "lvlmaze", "automap"):
            put(self.data, {f"global/excel/{t}.txt": table(("Id", "x"), ("1", "1"), ("50", "1"))})

    def keys(self, d2r=None) -> dict:
        d2r, todo = d2r or self.D2R, I.maps(self.data)
        return {"tree": I.cache_key({}, self.data, "", "", todo), **{
            (Path(m["name"]).stem, step): k for m in todo for step, k in
            (("stage", I.map_key(m, self.data, d2r, {})), ("light", I.light_key(m, self.data, d2r, "stage output", {})))}}

    def edit(self, root: Path, rel: str, old: bytes, new: bytes, d2r=None) -> set:
        """The keys that move when OLD becomes NEW in ROOT/REL (put back after)."""
        was, before = (root / rel).read_bytes(), self.keys()
        self.assertIn(old, was)
        put(root, {rel: was.replace(old, new, 1)})
        after = self.keys(d2r)
        put(root, {rel: was})
        self.assertEqual(before.keys(), after.keys())
        return {k for k in before if before[k] != after[k]}

    def test_a_table_edit_no_image_uses_moves_no_key(self):
        for t in ("skills", "missiles", "monstats", "monstats2", "states", "overlay", "itemtypes", "objects", "objpreset",
                  "monpreset", "lvlmaze", "automap"):
            rel = f"global/excel/{t}.txt"
            self.assertEqual(self.edit(self.data, rel, b"50\t1", b"50\t2"), set(), t)   # a cell
            self.assertEqual(self.edit(self.data, rel, b"1\t1\r\n", b""), set(), t)   # a row
            self.assertEqual(self.edit(self.data, rel, b"Id\tx", b"Id\ty"), set(), t)   # a column
        self.assertEqual(self.edit(self.data, "global/excel/levels.txt", b"300\t3\t28\t1", b"300\t3\t28\t7"), set())   # MonDen
        self.assertEqual(self.edit(self.data, "global/excel/levels.txt", b"104\t", b"200\t3\t29\r\n104\t"), set())   # a new level
        put(self.data, {I.S.LOD_DESC: b"a"})   # which every build and every new monster model rewrites
        self.assertEqual(self.edit(self.data, I.S.LOD_DESC, b"a", b"b"), set())

    def test_a_map_input_moves_that_maps_keys_and_the_tree_only(self):
        both, light = {"tree", ("a", "stage"), ("a", "light")}, {"tree", ("a", "light")}
        excel = "global/excel/"
        for want, root, rel, old, new in (
                (both, self.data, "global/tiles/pd2r25d/a.ds1", ds1((2, 7), (1, 5)), ds1((2, 7))),
                ({"tree", ("a", "stage")}, self.data, "global/tiles/PD2assets/Sub/a.dt1", b"a", b"a2"),   # light: by the stage's output
                (both, self.data, excel + "lvlprest.txt", b"a.ds1\t3", b"a.ds1\t7"),   # Dt1Mask: its tile files
                (both, self.data, excel + "levels.txt", b"300\t3", b"300\t4"),   # Pal: its act
                (light, self.data, excel + "levels.txt", b"300\t3\t28\t1\t100", b"300\t3\t28\t1\t90"),   # Intensity
                (light, self.lamps, "objects.txt", b"50\t9", b"50\t8"),   # the object row A's DS1 places
                (light, self.lamps, "monstats.txt", b"5\tlampx", b"5\totherx"),
                (light, self.lamps, "monstats2.txt", b"lampx\t9", b"lampx\t8"),
                ({"tree"}, self.lamps, "objects.txt", b"52\t9", b"52\t8")):   # a lamp no DS1 places
            self.assertEqual(self.edit(root, rel, old, new), want, (rel, old))

    def test_the_d2r_files_a_step_reads_move_it(self):
        base, D = self.keys(), self.D2R

        def moved(**new):
            now = self.keys({**D, **{k.replace("__", "/"): v for k, v in new.items()}})
            return {k for k in base if base[k] != now[k]}
        steps = {(m, s) for m in "ab" for s in ("stage", "light")}
        self.assertEqual(moved(**{"data/global/excel/objpreset.txt": "9"}), steps)   # the Fog objects and the lamps
        self.assertEqual(moved(**{"data/hd/model_lod_desc.bin": "9"}), steps)
        self.assertEqual(moved(**{"data/global/excel/levels.txt": "9"}), {("a", "light"), ("b", "light")})   # the stock ambient
        self.assertEqual(moved(**{I.OBJECT_IDS: {**D[I.OBJECT_IDS], "4 7": "52"}}), {("a", "light")})
        self.assertEqual(moved(**{"data/global/excel/skills.txt": "9", "filelist.txt": "9", "data/global/tiles/ACT5/x.dt1": "9"}), set())

    def test_the_spelling_a_stock_tile_file_was_stored_in_moves_no_key(self):
        # d2r_extract stores it once, in the first map's spelling
        base, rel = self.keys(), "data/global/tiles/ACT4/Lava/lavay.dt1"
        other = {**{k: v for k, v in self.D2R.items() if k != rel}, "data/global/tiles/act4/Lava/LavaY.dt1": "2"}
        self.assertEqual(self.keys(other), base)
        changed = self.keys({**other, "data/global/tiles/act4/Lava/LavaY.dt1": "9"})
        self.assertEqual({k for k in base if base[k] != changed[k]}, {(m, s) for m in "ab" for s in ("stage", "light")})

    def test_line_ends_of_the_text_inputs_move_no_key(self):
        base = self.keys()
        for f in self.lamps.iterdir():
            f.write_bytes(f.read_bytes().replace(b"\r\n", b"\n"))
        art = Path(self.lamps.parent / "art.json")
        self.assertEqual(self.keys(), base)
        for attr in ((I.A, "MANIFEST"), (I.L, "OVERRIDES")):
            got = []
            for blob in (b"a\nb\n", b"a\r\nb\r\n", b"a\nc\n"):
                art.write_bytes(blob)
                with mock.patch.object(*attr, art):
                    got.append(I.cache_key({}, self.data, "", "", I.maps(self.data)))
            self.assertEqual(got[0], got[1])
            self.assertNotEqual(got[0], got[2])

    def test_the_moved_keys_find_the_old_entries_until_an_input_changes(self):
        todo = I.maps(self.data)
        new = self.keys()
        old = {k: f"old {k}" for k in new}
        with mock.patch.object(I, "MOVED", {new[k]: old[k] for k in new}):
            self.assertEqual(self.keys(), old)
            store, hits = self.data.parent / "maps", []
            put(store, {old["a", "stage"] + "/.done": b"", old["a", "stage"] + "/out/f": b"cached"})

            def never(_out):
                self.fail("built again")
            got = I.cached_step(store, I.map_key(todo[0], self.data, self.D2R, {}), store / "w", never, hits)
            self.assertEqual((got / "f").read_bytes(), b"cached")
            self.assertEqual([p.name for p in store.iterdir()], [old["a", "stage"]])   # nothing copied
            put(self.data, {"global/tiles/pd2r25d/a.ds1": ds1()})   # a real change is no longer the old entry
            now = self.keys()
            self.assertEqual({k for k in now if now[k] != old[k]}, {"tree", ("a", "stage"), ("a", "light")})
            self.assertFalse({now["tree"], now["a", "stage"], now["a", "light"]} & set(old.values()))

    def test_the_tree_key_holds_installs_image_code_only(self):
        used = I.code_used("pd2_25d_install.py", I.IMAGE_CODE, I.NOT_IMAGE_CODE)
        for name in ("maps", "build", "build_map", "lay_map", "retexture", "dup_atlases", "renamed"):
            self.assertIn(f"pd2_25d_install.py:{name}", used)
        for name in ("", "main", "prune_installed", "map_key", "MOVED", "git_digests", "code_used", "publish"):
            self.assertNotIn(f"pd2_25d_install.py:{name}", used)
        source = (I.TOOLS / "pd2_25d_install.py").read_text("utf-8")
        for name in I.NOT_IMAGE_CODE[1:]:   # a renamed one would be keyed silently
            self.assertRegex(source, rf"(?m)^(def|class) {name}\b")


class StepKeyTests(unittest.TestCase):
    def test_a_tool_file_rekeys_only_its_own_step_and_install_rekeys_none(self):
        from unittest import mock
        with tempfile.TemporaryDirectory() as tmp:
            tools, data = Path(tmp) / "tools", Path(tmp) / "data"
            code = {"pd2_25d_stage.py": b"from pd2_25d_helper import x", "pd2_25d_light.py": b"l", "pd2_25d_upscale.py": b"u",
                    "pd2_25d_install.py": b"i", "pd2_25d_helper.py": b"import pd2_25d_deep", "pd2_25d_deep.py": b"d"}
            put(tools, code)
            put(data, {"global/tiles/pd2r25d/a.ds1": ds1(), "global/excel/levels.txt": b"Id\tLevelType\r\n300\t28\r\n"})
            A = dict(name="pd2r25d/a.ds1", dt1=[], act=4, biome="act4_lava", level=300, stock_level=104)
            d2r = {I.OBJECT_IDS: {}}

            def keys():
                return I.map_key(A, data, d2r, {}), I.light_key(A, data, d2r, "stage output", {})
            with mock.patch.object(I, "TOOLS", tools):
                stage1, lit = keys()
                put(tools, {"pd2_25d_install.py": b"i2", "pd2_25d_upscale.py": b"u2"})
                self.assertEqual(keys(), (stage1, lit))
                put(tools, {"pd2_25d_light.py": b"l2"})
                self.assertEqual(keys()[0], stage1)
                self.assertNotEqual(keys()[1], lit)
                lit = keys()[1]
                put(tools, {"pd2_25d_stage.py": b"from pd2_25d_helper import y"})   # light goes by the stage's output, not its code
                self.assertEqual(keys()[1], lit)
                self.assertNotEqual(keys()[0], stage1)
                stage1 = keys()[0]
                put(tools, {"pd2_25d_deep.py": b"d2"})   # a module the stage imports, through another, re-keys it
                self.assertNotEqual(keys()[0], stage1)
                self.assertEqual(keys()[1], lit)
                self.assertNotEqual(I.light_key(A, data, d2r, "other output", {}), lit)

    def test_every_step_key_holds_the_pd2_25d_modules_its_tool_imports(self):
        from unittest import mock
        with mock.patch.object(I, "FINE_KEYS", False):
            self.assertIn("pd2_25d_light.py", I.code_of("pd2_25d_stage.py"))   # stack_flat's model_class
        self.assertIn("pd2_25d_light.py:model_class", I.code_of("pd2_25d_stage.py"))


STAGE = b'''"""Stage."""
import sys
import pd2_25d_helper as H
from pd2_25d_light import model_class
SCALE = 4
UNUSED = 1


def build(a):
    """Builds."""
    return H.draw(a) * SCALE, model_class(a)   # a comment


def spare():
    return UNUSED


def main():
    return build(1)


if __name__ == "__main__":
    sys.exit(main())
'''
HELPER = b"import pd2_25d_deep\nOFF = 0\n\n\ndef draw(a):\n    return a + OFF\n\n\ndef other():\n    return 2\n"
LIGHT = b"import sys\n\n\ndef model_class(p):\n    return p\n\n\ndef verify(a):\n    return a\n\n\ndef main():\n    return verify(model_class(1))\n\n\nif __name__ == '__main__':\n    sys.exit(main())\n"


# code_used("pd2_25d_stage.py") of the fixture on Python 3.13 (#2505): the key format, pinned
PINNED_STAGE_KEY = {
    "pd2_25d_deep.py:": "d4634e5d990f6f4e562aafc95bed8d0e47e5d1e98499342b31c0c5f8458da0a8",
    "pd2_25d_helper.py:": "cea7042f1e2cc9235396553863fcc59b7ae8e379d60db5f1202a7820a13aa40c",
    "pd2_25d_helper.py:OFF": "855da1d69fedbb74b5195404d2eb46dc5e30d14ae3daf2811ac43b239c45bd92",
    "pd2_25d_helper.py:draw": "f961b0b2da3e9bf403725ec974e495913bc6476eaff466a8829fe12593c1e6b7",
    "pd2_25d_light.py:": "f7252e3c1dbe1d5edf1f34c020a58a05b55f706b2c1d9479eae91f9a9d4be275",
    "pd2_25d_light.py:model_class": "0145501ddd0bee61044a529a6b24292d146f8816806268c5bd69c345f304e50f",
    "pd2_25d_stage.py:": "67800d57ccacd8e99be73318647231d06da04d446f6d985b1023fca6287f44b1",
    "pd2_25d_stage.py:SCALE": "71b7105bbe538e817835bac107f374d7650bd72cce7a9de5c8e54bb13e9670f3",
    "pd2_25d_stage.py:__main__": "ccadb48a0e9e8f52be639870abfcc7790c9aedf12a9a68fb216b33610df6910e",
    "pd2_25d_stage.py:build": "9a57c725ff1a717976c09bc2c1480a48a313d7a575cdf2752b95364fad93c268",
    "pd2_25d_stage.py:main": "a860389230a609681dc6183d7263b2611dab8fefd5194b2d4c8143ccc103a37c",
    "python": "3.13",
}


class FineKeyTests(unittest.TestCase):
    """#2505: each step is keyed by the code it can run, not whole files (PD2R_25D_FINE_KEYS=0: whole files)."""
    def setUp(self):
        from unittest import mock
        self.tmp = tempfile.TemporaryDirectory()
        self.tools = Path(self.tmp.name)
        put(self.tools, {"pd2_25d_stage.py": STAGE, "pd2_25d_helper.py": HELPER, "pd2_25d_light.py": LIGHT,
                         "pd2_25d_deep.py": b"print('import time')\n", "pd2_25d_automap.py": b"x = 1\n"})
        self.patch = mock.patch.object(I, "TOOLS", self.tools)
        self.patch.start()

    def tearDown(self):
        self.patch.stop()
        self.tmp.cleanup()

    def edit(self, name, old, new):
        src = (self.tools / name).read_bytes()
        self.assertIn(old, src)
        (self.tools / name).write_bytes(src.replace(old, new))

    def test_unreached_code_comments_and_docstrings_hit(self):
        stage, light = I.code_used("pd2_25d_stage.py"), I.code_used("pd2_25d_light.py")
        self.edit("pd2_25d_stage.py", b"return UNUSED", b"return UNUSED + 1")         # a function main never reaches
        self.edit("pd2_25d_stage.py", b"UNUSED = 1", b"UNUSED = 2")                   # a constant only it reads
        self.edit("pd2_25d_stage.py", b"# a comment", b"# another comment")
        self.edit("pd2_25d_stage.py", b'"""Builds."""', b'"""Builds the map."""')
        self.edit("pd2_25d_helper.py", b"return 2", b"return 3")                      # helper code the stage never calls
        self.edit("pd2_25d_light.py", b"return a\n", b"return a + 1\n")               # light's verify: not the stage's
        self.edit("pd2_25d_automap.py", b"x = 1", b"x = 2")                           # a module no step imports
        self.assertEqual(I.code_used("pd2_25d_stage.py"), stage)
        self.assertNotEqual(I.code_used("pd2_25d_light.py"), light)

    def test_reached_code_misses(self):
        for name, old, new in (("pd2_25d_stage.py", b"* SCALE", b"* SCALE * 1"),      # the entry's own function
                               ("pd2_25d_stage.py", b"SCALE = 4", b"SCALE = 2"),      # a constant it reads
                               ("pd2_25d_helper.py", b"a + OFF", b"a - OFF"),         # a module attribute it calls
                               ("pd2_25d_helper.py", b"OFF = 0", b"OFF = 1"),         # ... and what that reads
                               ("pd2_25d_light.py", b"return p", b"return p * 2"),    # a name it imports
                               ("pd2_25d_deep.py", b"'import time'", b"'changed'")):  # import-time code, two modules down
            before = I.code_used("pd2_25d_stage.py")
            self.edit(name, old, new)
            self.assertNotEqual(I.code_used("pd2_25d_stage.py"), before, (name, old))

    def test_the_default_switches_code_of_and_the_step_keys(self):
        from unittest import mock
        with mock.patch.object(I, "FINE_KEYS", False):   # PD2R_25D_FINE_KEYS=0: the rollback
            self.assertEqual(set(I.code_of("pd2_25d_stage.py")), {"pd2_25d_stage.py", "pd2_25d_helper.py",
                                                                   "pd2_25d_light.py", "pd2_25d_deep.py"})
        with mock.patch.object(I, "FINE_KEYS", True):
            self.assertEqual(I.code_of("pd2_25d_stage.py"), I.code_used("pd2_25d_stage.py"))
            data = self.tools / "data"
            put(data, {"global/tiles/pd2r25d/a.ds1": b"a", "global/excel/levels.txt": b"Id\tLevelType\r\n300\t28\r\n"})
            A = dict(name="pd2r25d/a.ds1", dt1=[], act=4, biome="act4_lava", level=300, stock_level=104)
            stage1 = I.map_key(A, data, {}, {})
            self.edit("pd2_25d_light.py", b"return a\n", b"return a + 1\n")
            self.assertEqual(I.map_key(A, data, {}, {}), stage1)
            self.edit("pd2_25d_light.py", b"return p", b"return p * 2")
            self.assertNotEqual(I.map_key(A, data, {}, {}), stage1)

    def test_the_default_comes_from_the_environment(self):
        import importlib.util
        for env, fine in ((None, True), ("1", True), ("0", False)):
            from unittest import mock
            with mock.patch.dict(os.environ, {} if env is None else {"PD2R_25D_FINE_KEYS": env}):
                if env is None:
                    os.environ.pop("PD2R_25D_FINE_KEYS", None)
                spec = importlib.util.spec_from_file_location("pd2_25d_install_env", Path(I.__file__))
                m = importlib.util.module_from_spec(spec)
                spec.loader.exec_module(m)
                self.assertEqual(m.FINE_KEYS, fine, env)

    @unittest.skipUnless(sys.version_info[:2] == (3, 13), "ast.dump differs between minor versions: pinned on 3.13")
    def test_the_key_output_is_pinned(self):
        """A change here re-keys every map's steps: make it on purpose (a new key costs one full rebuild)."""
        self.assertEqual(I.code_used("pd2_25d_stage.py"), PINNED_STAGE_KEY)

    def test_the_real_steps(self):
        self.patch.stop()
        try:
            stage = I.code_used("pd2_25d_stage.py")
            self.assertIn("pd2_25d_stage.py:build", stage)
            self.assertIn("pd2_25d_stage.py:sprite_scene", stage)   # build runs it as its own subcommand
            self.assertIn("pd2_25d_light.py:model_class", stage)
            self.assertNotIn("pd2_25d_light.py:verify", stage)
            self.assertIn("pd2_25d_light.py:verify", I.code_used("pd2_25d_light.py"))
            self.assertIn("pd2_25d_upscale.py:atlas", I.code_used("pd2_25d_upscale.py"))
            self.assertFalse([k for k in I.code_used("pd2_25d_install.py") if k.startswith("pd2_25d_automap")])
        finally:
            self.patch.start()


class NoUpscaleTests(unittest.TestCase):
    """#2970: the install never starts Real-ESRGAN: no probe, no upscale, no flag."""
    def test_devices_come_from_the_store_or_error_without_probing(self):
        from unittest import mock
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(I.U, "devices") as probe:
            cache = Path(tmp)
            with self.assertRaises(I.InstallError) as e:
                I.Devices(cache).stored()   # no devices.json
            self.assertIn("never probes", str(e.exception))
            dev = I.Devices(cache)
            (cache / "devices.json").write_text(json.dumps({"of": dev.of, "devices": ["0 GPU"]}), encoding="utf-8")
            self.assertEqual(I.Devices(cache).stored(), ["0 GPU"])
            (cache / "devices.json").write_text(json.dumps({"of": {"esrgan": "old"}, "devices": ["0 GPU"]}), encoding="utf-8")
            with self.assertRaises(I.InstallError):   # stale pins/runtime
                I.Devices(cache).stored()
            self.assertEqual(probe.call_count, 0)

    def test_build_map_stops_at_an_upscale_miss_and_runs_no_upscaler(self):
        from unittest import mock
        ran = []

        def step(store, key, out, make, hits, miss=None):   # every step a miss
            make(out)
            return out
        m = {"name": "ashenplains1", "act": 1, "biome": 1, "dt1": [], "level": 1, "stock_level": 1}
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(I.U, "devices") as probe,                 mock.patch.object(I, "cached_step", step), mock.patch.object(I, "run", lambda *c: ran.append(c)),                 mock.patch.object(I, "map_key", lambda *a: "k1"), mock.patch.object(I, "step_key", lambda **k: "ku"),                 mock.patch.object(I, "kept_sha", lambda *a: ""), mock.patch.object(I, "code_of", lambda n: {}):
            t = Path(tmp)
            with self.assertRaises(I.InstallError) as e:
                I.build_map(0, m, t, t, {}, t, t / "esrgan.exe", t, t, {"devices": []})
            self.assertIn("ashenplains1", str(e.exception))
            self.assertIn("ku", str(e.exception))
            self.assertIn("owner's direct approval", str(e.exception))
            self.assertEqual(len(ran), 1)   # stage 1x only
            self.assertNotIn("pd2_25d_upscale", str(ran))
            self.assertEqual(probe.call_count, 0)

    def test_no_opt_in_flag(self):
        with self.assertRaises(SystemExit):
            I.main(["--allow-upscale"])
        self.assertNotIn("allow-upscale", I.__doc__)

class MergeTests(unittest.TestCase):
    def test_lod_merge_replays_each_maps_add_in_map_order_onto_the_one_before(self):
        calls = []

        def add(table, new_to_donor, bounds, own):
            calls.append((table, new_to_donor, bounds, own))
            return table + b"+" + ",".join(new_to_donor).encode()
        A = [[["a1", "donor", [[0, 0, 0], [1, 1, 1]]], ["a2", "donor", [[0, 0, 0], [2, 2, 2]]]], {"a1": [[[[0, 0, 0], [1, 1, 1]]]]}]
        B = [[["b1", "donor", [[0, 0, 0], [3, 3, 3]]]], None]
        self.assertEqual(I.merge_lod(b"base", [A, B], add), b"base+a1,a2+b1")
        self.assertEqual(calls[0], (b"base", {"a1": "donor", "a2": "donor"},
                                    {"a1": [[0, 0, 0], [1, 1, 1]], "a2": [[0, 0, 0], [2, 2, 2]]}, A[1]))
        self.assertEqual(calls[1][0], b"base+a1,a2")   # B goes onto A's table, as in a serial chain
        self.assertEqual(I.merge_lod(b"base", [B, A], add), b"base+b1+a1,a2")
        self.assertEqual(I.merge_lod(b"base", [], add), b"base")

    def test_two_maps_of_one_wall_group_lay_their_own_atlases_and_names(self):
        T = "hd/env/texture/pd2r25d/wallsprite/t/act4-fort-a4"
        P = "data/hd/env/model/pd2r25d/wallsprite/t/act4-fort-a4/wall_1_3_0.model"
        with tempfile.TemporaryDirectory() as tmp:
            tmp, maps = Path(tmp), {}
            for stem in ("hole", "dclone"):
                src = tmp / stem
                for rel, body in ((f"{T}_alb.texture", stem), (f"{T}-b0_alb.texture", stem),
                                  ("hd/env/texture/pd2r25d/wallsprite/flat_nrm.texture", "same"), (P[len("data/"):], stem),
                                  (f"hd/env/preset/pd2r25d/{stem}.json", json.dumps({"model": P}))):
                    (src / "data" / rel).parent.mkdir(parents=True, exist_ok=True)
                    (src / "data" / rel).write_text(body, "utf-8")
                (src / I.S.LOD_ADD).write_text(json.dumps([[[P, "donor", []]], None]), "utf-8")
                maps[stem] = src
            laid, dest, models = {}, tmp / "all", []
            adds = {s: I.lay_map(src, dest, s, models, laid) for s, src in maps.items()}
            self.assertEqual([(o.relative_to(dest).as_posix(), s) for _f, o, s in models],   # own_model's, in workers
                             [(P[len("data/"):].replace("a4/", f"a4-{s}/"), s) for s in maps])
            for s in maps:
                self.assertEqual((dest / f"{T}-{s}_alb.texture").read_text("utf-8"), s)
                self.assertEqual((dest / f"{T}-b0-{s}_alb.texture").read_text("utf-8"), s)
                want = P.replace("act4-fort-a4/", f"act4-fort-a4-{s}/")
                self.assertEqual(json.loads((dest / f"hd/env/preset/pd2r25d/{s}.json").read_text("utf-8")), {"model": want})
                self.assertEqual(adds[s][0][0][0], want)
            self.assertFalse((dest / f"{T}_alb.texture").exists())
            textures = [r for r in laid if r.endswith(".texture")]
            self.assertEqual(len(textures), len(set(textures)))
            pit = tmp / "pit"
            (pit / "data/hd/env/texture/pd2r25d/wallsprite").mkdir(parents=True)
            (pit / "data/hd/env/texture/pd2r25d/wallsprite/flat_nrm.texture").write_text("other", "utf-8")
            (pit / I.S.LOD_ADD).write_text("[[], null]", "utf-8")
            with self.assertRaises(I.InstallError):   # two maps, two files, one path
                I.lay_map(pit, dest, "pit", [], laid)

    def test_two_maps_of_one_stem_laying_one_wall_model_fail(self):
        rel = "hd/env/model/pd2r25d/wallsprite/t/act4-fort-a4/wall_1_3_0.model"
        with tempfile.TemporaryDirectory() as tmp:
            tmp, laid, models = Path(tmp), {}, []
            for d in ("one", "two"):
                put(tmp / d, {f"data/{rel}": d.encode(), I.S.LOD_ADD: b"[[], null]"})
            I.lay_map(tmp / "one", tmp / "all", "pit", models, laid)
            with self.assertRaisesRegex(I.InstallError, "pit and pit built different files"):
                I.lay_map(tmp / "two", tmp / "all", "pit", models, laid)
            self.assertEqual(len(models), 1)

    def test_own_model_writes_what_the_serial_retexture_wrote(self):
        import sys
        fake = (b"import json, types\n"
                b"Gr2File = types.SimpleNamespace(read=lambda b: b)\n"
                b"parse_tree = json.loads\n"
                b"Writer = lambda g: types.SimpleNamespace(build=lambda t: types.SimpleNamespace(write=lambda: json.dumps(t).encode()))\n")
        alb = "data/hd/env/texture/pd2r25d/wallsprite/t/act4-fort-a4_alb.texture"
        blob = json.dumps({"Textures": [{"FromFileName": alb}], "Materials": [{"Texture": {"FromFileName": alb}}]}).encode()
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            put(tmp, {"mxl/tools/d2r_model.py": fake, "src.model": blob, "out.model": b"stale"})
            sys.modules.pop("d2r_model", None)
            try:
                I.own_model(tmp / "src.model", tmp / "out.model", "dclone", tmp / "mxl")
                import d2r_model
                want = I.retexture(blob, "dclone", d2r_model)   # the serial path before #2500
            finally:
                sys.modules.pop("d2r_model", None)
                sys.path.remove(str(tmp / "mxl/tools"))
            self.assertEqual((tmp / "out.model").read_bytes(), want)
            self.assertIn(b"act4-fort-a4-dclone_alb.texture", want)

    def test_a_wall_model_names_its_own_maps_atlas_and_a_stale_name_fails(self):
        import types
        alb = "data/hd/env/texture/pd2r25d/wallsprite/t/act4-fort-a4_alb.texture"
        nrm = "data/hd/env/texture/pd2r25d/wallsprite/flat_nrm.texture"

        def fake(write):   # d2r_model's read / parse / write, the tree as plain dicts
            return types.SimpleNamespace(Gr2File=types.SimpleNamespace(read=lambda b: b), parse_tree=lambda g: json.loads(g),
                                         Writer=lambda g: types.SimpleNamespace(build=lambda t: types.SimpleNamespace(
                                             write=lambda: write(t))))
        shared = {"FromFileName": alb}
        blob = json.dumps({"Textures": [{"FromFileName": nrm}, shared], "Materials": [{"Texture": shared}, {}]}).encode()
        dm = fake(lambda t: json.dumps(t).encode())
        out = json.loads(I.retexture(blob, "dclone", dm))
        self.assertEqual([t["FromFileName"] for t in out["Textures"]],
                         [nrm, "data/hd/env/texture/pd2r25d/wallsprite/t/act4-fort-a4-dclone_alb.texture"])
        with self.assertRaises(I.InstallError):   # a writer that kept the shared name
            I.retexture(blob, "dclone", fake(lambda t: blob))

    def test_exact_copies_of_an_atlas_go_and_their_models_name_the_kept_one(self):
        """#2507: one file per distinct atlas, the first by path kept; a renamed wall model and a laid floor model are
        re-pointed, and a model left naming a dropped atlas fails."""
        import types
        t, m = "hd/env/texture/pd2r25d/wallsprite/t/", "hd/env/texture/pd2r25d/wallsprite/m/"
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            put(out, {t + "g-b_alb.texture": b"same", t + "g-a_alb.texture": b"same", t + "h-a_alb.texture": b"diff",
                      m + "x_floor_alb.texture": b"floor", m + "xv2_floor_alb.texture": b"floor", m + "y_floor_alb.texture": b"flo2"})
            alias = I.dup_atlases(out)
            self.assertEqual(alias, {"data/" + t + "g-b_alb.texture": "data/" + t + "g-a_alb.texture",
                                     "data/" + m + "xv2_floor_alb.texture": "data/" + m + "x_floor_alb.texture"})
            self.assertEqual(sorted(f.name for f in out.rglob("*.texture")),
                             ["g-a_alb.texture", "h-a_alb.texture", "x_floor_alb.texture", "y_floor_alb.texture"])
        dm = types.SimpleNamespace(Gr2File=types.SimpleNamespace(read=lambda b: b), parse_tree=json.loads,
                                   Writer=lambda g: types.SimpleNamespace(build=lambda tr: types.SimpleNamespace(
                                       write=lambda: json.dumps(tr).encode())))
        model = lambda alb: json.dumps({"Textures": [{"FromFileName": alb}], "Materials": []}).encode()  # noqa: E731
        wall = json.loads(I.retexture(model("data/" + t + "g_alb.texture"), "b", dm, alias))
        self.assertEqual(wall["Textures"][0]["FromFileName"], "data/" + t + "g-a_alb.texture")
        floor = json.loads(I.retexture(model("data/" + m + "xv2_floor_alb.texture"), None, dm, alias))
        self.assertEqual(floor["Textures"][0]["FromFileName"], "data/" + m + "x_floor_alb.texture")
        stale = types.SimpleNamespace(**{**vars(dm), "Writer": lambda g: types.SimpleNamespace(
            build=lambda tr: types.SimpleNamespace(write=lambda: model("data/" + m + "xv2_floor_alb.texture")))})
        with self.assertRaises(I.InstallError):
            I.retexture(model("data/" + m + "xv2_floor_alb.texture"), None, stale, alias)

    def test_jobs_default_every_core_but_two_and_the_env_overrides(self):
        import os
        from unittest import mock
        with mock.patch.dict(os.environ, {"PD2R_25D_JOBS": "3"}):
            self.assertEqual(I.jobs(), 3)
        with mock.patch.dict(os.environ, {"PD2R_25D_JOBS": ""}), mock.patch("os.cpu_count", return_value=16):
            self.assertEqual(I.jobs(), 14)


class ReferenceTests(unittest.TestCase):
    def test_a_populated_base_may_hold_every_rebuilt_maps_older_entries(self):
        import struct
        from types import SimpleNamespace
        from unittest import mock

        def table(*entries):   # model_lod_desc.bin with entries of no LODs: {key: bounds byte}
            return struct.pack("<6i", len(entries), 20, 0, 0, 0, 0) + b"".join(
                struct.pack("<I", k) + bytes([b]) * 28 + struct.pack("<3I", 0, 0, 32) for k, b in entries)
        base = table((1, 0), (2, 0), (9, 0))      # stock 9; maps A (model 1) and B (model 2) from an older build
        merged = table((1, 1), (2, 1), (9, 0))
        self.assertEqual(I.S.lost_entries(base, merged, {1}), ["00000002"])   # A's own keys alone: B's flags
        self.assertEqual(I.S.lost_entries(base, merged, {1, 2}), [])
        self.assertEqual(I.S.lost_entries(base, table((1, 1), (2, 1), (9, 1)), {1, 2}), ["00000009"])
        with tempfile.TemporaryDirectory() as tmp:
            out, mxl = Path(tmp) / "out", Path(tmp) / "mxl"
            for n, model in (("a", "data/x.model"), ("b", "data/yy.model")):
                put(out, {f"hd/env/preset/pd2r25d/{n}.json": b'{"entities": [{"components": [{"filename": "%s"}]}]}' % model.encode()})
            maps = [{"name": "pd2r25d/a.ds1"}, {"name": "pd2r25d/b.ds1"}]
            got = {"models": 1, "textures": 0, "problems": []}
            put(Path(tmp), {"base.bin": table((12, 0), (13, 0), (9, 0))})   # fnv is len: both maps' older entries, stock 9
            put(out, {I.S.LOD_DESC: table((12, 1), (13, 1), (9, 0))})
            with (mock.patch.dict(sys.modules, {"model_lod_desc": SimpleNamespace(fnv=len)}),
                  mock.patch.object(sys, "path", sys.path.copy()),
                  mock.patch.object(I.S, "audit", return_value=got) as audit,
                  mock.patch.object(I, "ProcessPoolExecutor", I.ThreadPoolExecutor)):
                I.check_references(out, Path(tmp), Path(tmp) / "base.bin", mxl, maps)
                self.assertEqual([c.args[5] for c in audit.call_args_list], [{12, 13}, {12, 13}])   # both maps' keys, each audit
                put(out, {I.S.LOD_DESC: table((12, 1), (13, 1), (9, 1))})
                with self.assertRaisesRegex(I.InstallError, "00000009"):   # the base check runs once, in install (#2500)
                    I.check_references(out, Path(tmp), Path(tmp) / "base.bin", mxl, maps)


class PreflightTests(unittest.TestCase):
    """#3090: --preflight counts the maps whose upscale step is cached, missing, or not keyable yet (no stage 1x)."""
    def test_counts_hits_misses_and_maps_with_no_stage1(self):
        import contextlib
        import io
        from unittest import mock
        with tempfile.TemporaryDirectory() as tmp:
            store = Path(tmp) / "maps"
            for k in ("s1a", "s1b"):
                (store / k / "out/export").mkdir(parents=True)
                (store / k / "out/export" / "a_atlas.png").write_bytes(k.encode())
                (store / k / ".done").write_text(k)
            maps_ = [{"name": n} for n in ("hit", "miss", "none")]
            ka = I.upscale_key(store / "s1a" / "out", {})
            (store / ka).mkdir()
            (store / ka / ".done").write_text(ka)
            out = io.StringIO()
            with mock.patch.object(I, "map_env", return_value={}), mock.patch.object(I, "Devices"), \
                    mock.patch.object(I, "map_key", side_effect=lambda m, *_: {"hit": "s1a", "miss": "s1b"}.get(m["name"], "gone")), \
                    mock.patch.object(I, "build_map", side_effect=AssertionError("a build step ran")), \
                    contextlib.redirect_stdout(out):
                code = I.preflight(Path(tmp), Path(tmp), {}, Path(tmp), Path(tmp), maps_, stage1=False)
            r = json.loads(out.getvalue())
            self.assertEqual(code, 1)
            self.assertEqual((r["upscale_hits"], r["misses"], r["no_stage1"]), (1, ["miss"], ["none"]))

if __name__ == "__main__":
    unittest.main()
