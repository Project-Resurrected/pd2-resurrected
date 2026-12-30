"""2.5D installer cache validation, pruning and junction publication."""
import json
import os
import stat
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import pd2_25d_install as I  # noqa: E402
from test_pd2_25d_install import put  # noqa: E402


def writable_tree(root: Path):
    for f in root.rglob("*"):
        if f.is_file():
            os.chmod(f, stat.S_IREAD | stat.S_IWRITE)


class KeptShaTests(unittest.TestCase):
    def test_a_finished_entry_keeps_its_tree_sha_and_a_work_folder_is_hashed(self):
        with tempfile.TemporaryDirectory() as tmp:
            entry, work = Path(tmp) / "key", Path(tmp) / "work"
            for root in (entry / "out", work / "s1"):
                put(root, {"1x/a.bin": b"a", "export/b.bin": b"b"})
            (entry / ".done").write_text("key", "utf-8")
            want = I.tree_sha(entry / "out" / "1x")
            self.assertEqual(I.kept_sha(entry / "out", "1x"), want)
            self.assertEqual((entry / ".sha-1x").read_text("utf-8"), want)
            (entry / "out/1x/a.bin").write_bytes(b"changed")   # never happens to an entry: shows the kept sha is read
            self.assertEqual(I.kept_sha(entry / "out", "1x"), want)
            self.assertEqual(I.kept_sha(work / "s1", "1x"), want)   # a miss's work folder: hashed, nothing kept
            self.assertFalse(list(work.glob(".sha*")))
            self.assertEqual(I.kept_sha(entry / "out"), I.tree_sha(entry / "out"))
            self.assertTrue((entry / ".sha").exists())


class PruneTests(unittest.TestCase):
    def test_keeps_every_finished_entry_drops_old_tmp_and_del(self):
        import os
        with tempfile.TemporaryDirectory() as tmp:
            store = Path(tmp)
            for i, n in enumerate(("old", "mid", "new", "used", "k.1.tmp", "k.2.tmp", "x.del")):
                (store / n).mkdir()
                os.utime(store / n, (1000 + i, 1000 + i))
            os.utime(store / "k.2.tmp")   # a copy in progress now
            I.prune_maps(store)   # (c) a 1-map build keeps the other maps' entries, however old
            self.assertEqual(sorted(o.name for o in store.iterdir()), ["k.2.tmp", "mid", "new", "old", "used"])


class SharedTests(unittest.TestCase):
    """#2489: one read-only tree per build key, junctioned into each mod; nothing writes through a link."""

    def test_publish_is_a_read_only_copy_and_the_first_of_a_key_stays(self):
        import os
        with tempfile.TemporaryDirectory() as tmp:
            built, shared = Path(tmp) / "built", Path(tmp) / "installed" / "k"
            put(built, {"hd/env/model/pd2r25d/a.model": b"m", "hd/env/texture/pd2r25d/t.texture": b"t"})
            I.publish(built, ["hd/env/model/pd2r25d/a.model"], shared, Path(tmp) / "data")
            f = shared / "hd/env/model/pd2r25d/a.model"
            self.assertNotEqual(f.stat().st_ino, (built / "hd/env/model/pd2r25d/a.model").stat().st_ino)
            with self.assertRaises(PermissionError):   # what an older install's sync through a junction would do
                f.write_bytes(b"through the link")
            self.assertTrue((shared / "hd/env/texture/pd2r25d").is_dir())   # every junction has its target
            put(built, {"hd/env/model/pd2r25d/a.model": b"other"})
            I.publish(built, ["hd/env/model/pd2r25d/a.model"], shared, Path(tmp) / "data")   # another lane's publish of the same key
            self.assertEqual(f.read_bytes(), b"m")
            self.assertEqual([p.name for p in shared.parent.iterdir()], ["k"])
            os.chmod(f, 0o666)

    def run_main(self, tmp: Path, built: dict, maps=(), link=()):
        """main in copy mode (LINK: ["--link", MOD_DATA]) on a mocked build of BUILT (rel: bytes) -> the build mock."""
        from unittest import mock
        put(tmp / "game", {".build.info": b"v1"})
        args = ["--game", str(tmp / "game"), "--data", str(tmp / "proj"), "--cache", str(tmp / "cache"), *link]
        def build(*a):
            out = tmp / "built"
            if out.exists():
                writable_tree(out)
            put(out, built)
            return out
        with mock.patch.dict(os.environ, {"PD2R_MXL": str(tmp), "PD2R_ESRGAN": str(tmp / "x.exe")}),                 mock.patch.object(I, "maps", return_value=list(maps)),                 mock.patch.object(I, "cache_key", return_value="k"),                 mock.patch.object(I, "pd2r_names", side_effect=lambda m, d: m),                 mock.patch.object(I, "d2r_extract", return_value={}),                 mock.patch.object(I, "build", side_effect=build) as b:
            I.main(args)
        return b

    def test_a_scene_changed_since_the_check_fails_warm_as_cold_and_lays_nothing(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            data, img = tmp / "proj/files/data", "hd/env/model/pd2r25d/a.model"
            built = {img: b"m", "hd/env/texture/pd2r25d/t.texture": b"t", "hd/env/preset/pd2r25d/x.json": b"{}"}
            put(data, {"hd/env/preset/pd2r25d/x.json": b"{}"})
            self.assertEqual(self.run_main(tmp, built).call_count, 1)
            self.assertEqual(self.run_main(tmp, built).call_count, 0)   # complete and matching: reused
            put(data, {"hd/env/preset/pd2r25d/x.json": b"{1}"})   # a scene-only change: the key stays
            with self.assertRaises(SystemExit) as warm:
                self.run_main(tmp, built)
            self.assertIn("x.json", str(warm.exception))
            with self.assertRaises(SystemExit):   # the cold path refuses the same build
                I.check_against_git(tmp / "built", data, tmp / "keep")
            self.assertEqual((data / img).read_bytes(), b"m")   # what was laid stays
            writable_tree(tmp / "cache")

    def test_a_monsters_new_lod_entry_leaves_the_tree_valid_and_a_maps_changed_one_does_not(self):
        import struct

        def lod(**entries):   # {model: its mesh type}, one bare entry each
            rows = [struct.pack("<I28x3I", I.R.fnv1a(f"data/hd/env/model/{m}.model"), 0, 0, t) for m, t in entries.items()]
            return struct.pack("<2i", len(rows), 4) + b"".join(rows)
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            data, scene = tmp / "proj/files/data", b'{"entities": [{"filename": "data/hd/env/model/Wall.model"}]}'
            built = {"hd/env/model/pd2r25d/a.model": b"m", "hd/env/texture/pd2r25d/t.texture": b"t",
                     "hd/env/preset/pd2r25d/x.json": scene, I.S.LOD_DESC: lod(wall=1)}
            put(data, {"hd/env/preset/pd2r25d/x.json": scene, I.S.LOD_DESC: lod(wall=1)})
            self.assertEqual(self.run_main(tmp, built).call_count, 1)
            put(data, {I.S.LOD_DESC: lod(monster=1, wall=1)})   # #3629
            self.assertEqual(self.run_main(tmp, built).call_count, 0)
            put(data, {I.S.LOD_DESC: lod(monster=1, wall=2)})
            with self.assertRaises(SystemExit) as e:
                self.run_main(tmp, built)
            self.assertIn(I.S.LOD_DESC, str(e.exception))
            writable_tree(tmp / "cache")

    def test_link_onto_mod_data_with_a_stale_bin_stops_before_anything_is_built(self):
        import struct
        old, cur = struct.pack("<2i", 0, 4), struct.pack("<2iI28x3I", 1, 4, 0x1234, 0, 0, 1)   # #3043: an entry short
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            put(tmp / "proj/files/data", {I.S.LOD_DESC: cur})
            put(tmp / "mod", {I.S.LOD_DESC: old})
            with self.assertRaises(SystemExit) as e:
                self.run_main(tmp, {}, link=["--link", str(tmp / "mod")])
            self.assertNotEqual(e.exception.code, 0)
            self.assertIn(str(tmp / "mod" / I.S.LOD_DESC), str(e.exception))
            self.assertFalse((tmp / "cache").exists())   # nothing built, published or linked
            put(tmp / "mod", {I.S.LOD_DESC: cur + b"pad"})   # same entries: passes
            I.check_mod_bin(tmp / "proj/files/data", tmp / "mod")

    def test_an_empty_or_partial_tree_is_built_again_and_replaced(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            img = "hd/env/model/pd2r25d/a.model"
            built = {img: b"m", "hd/env/texture/pd2r25d/t.texture": b"t"}
            shared = tmp / "cache/installed/k"
            shared.mkdir(parents=True)   # an empty key folder
            self.assertIs(I.verify_installed(shared, tmp / "proj/files/data", []), False)
            self.assertEqual(self.run_main(tmp, built).call_count, 1)
            self.assertEqual((tmp / "proj/files/data" / img).read_bytes(), b"m")
            os.chmod(shared / img, stat.S_IREAD | stat.S_IWRITE)
            (shared / img).unlink()   # damaged after publish
            self.assertIs(I.verify_installed(shared, tmp / "proj/files/data", []), False)
            self.assertEqual(self.run_main(tmp, built).call_count, 1)
            self.assertEqual((shared / img).read_bytes(), b"m")
            self.assertIs(I.verify_installed(shared, tmp / "proj/files/data", []), True)
            writable_tree(tmp / "cache")

    def test_a_tree_from_before_the_manifest_is_checked_by_its_scenes_models_then_kept(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            data, shared = tmp / "data", tmp / "installed/k"
            m = {"name": "pd2r25d/x.ds1"}
            scene = {"dependencies": {"models": [{"path": "data/hd/env/model/pd2r25d/x/a.model"},
                                                 {"path": "data/hd/env/model/stock/b.model"}]}}   # D2R's own: not ours
            put(data, {"hd/env/preset/pd2r25d/x.json": json.dumps(scene).encode()})
            put(shared, {"hd/env/model/pd2r25d/x/a_lod0.model": b"m", "hd/env/texture/pd2r25d/t.texture": b"t"})
            self.assertIs(I.verify_installed(shared, data, [m]), True)   # no rebuild of today's trees
            self.assertEqual(set(json.loads((shared / I.MANIFEST).read_text("utf-8"))["checked"]),
                             set(I.scene_rels([m])))
            self.assertIs(I.verify_installed(shared, data, [m]), True)
            put(data, {"hd/env/preset/pd2r25d/x.json": b"{}"})
            with self.assertRaises(SystemExit):
                I.verify_installed(shared, data, [m])
            (shared / I.MANIFEST).unlink()
            (shared / "hd/env/model/pd2r25d/x/a_lod0.model").unlink()
            put(data, {"hd/env/preset/pd2r25d/x.json": json.dumps(scene).encode()})
            self.assertIs(I.verify_installed(shared, data, [m]), False)   # a model the scene names is missing

    def test_a_linked_file_is_unlinked_before_it_is_replaced(self):
        with tempfile.TemporaryDirectory() as tmp:
            cache, merged = Path(tmp) / "cache", Path(tmp) / "merged"
            put(cache, {"a": b"map a", "b": b"map b"})
            merged.mkdir()
            I.link_or_copy(cache / "a", merged / "x")
            I.link_or_copy(cache / "b", merged / "x")   # a later map's file of the same path
            self.assertEqual(((cache / "a").read_bytes(), (merged / "x").read_bytes()), (b"map a", b"map b"))

    @unittest.skipUnless(os.name == "nt", "windows-only: junctions (cmd mklink) and kernel32")
    def test_prune_keeps_the_newest_and_the_current_tree(self):
        import os
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for i, n in enumerate(["cur", "a", "b", "c", "d", "e"]):
                put(root / n, {"f": n.encode()})
                os.chmod(root / n / "f", 0o444)
                os.utime(root / n, (1000 + i, 1000 + (0 if n == "cur" else i)))
            (root / "x.del").mkdir()
            put(root / f"k.{os.getpid()}.tmp", {"f": b"a publish in progress"})
            put(root / "k.999999999.tmp", {"f": b"its process died"})
            os.chmod(root / "k.999999999.tmp" / "f", 0o444)
            I.prune_installed(root, "cur")
            self.assertEqual(sorted(o.name for o in root.iterdir()), ["c", "cur", "d", "e", f"k.{os.getpid()}.tmp"])

    @unittest.skipUnless(os.name == "nt", "windows-only: junctions (cmd mklink)")
    def test_prune_keeps_a_tree_a_slot_junction_points_into(self):
        from unittest import mock
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            root = tmp / "cache/installed"
            for i, n in enumerate(["old", "a", "b", "c", "d", "cur"]):
                put(root / n, {I.IMAGES[0] + "/f": n.encode()})
                os.utime(root / n, (1000 + i, 1000 + i))
            (tmp / "slots/Slot3/mods").mkdir(parents=True)
            link = tmp / "slots/Slot3/mods/pd2r"
            subprocess.run(["cmd", "/c", "mklink", "/J", str(link), str(root / "old" / I.IMAGES[0])],
                           check=True, capture_output=True)
            try:
                with mock.patch.dict(os.environ, {"PD2R_SLOTS_DIR": str(tmp / "slots")}):
                    linked = I.linked_trees(tmp / "cache", tmp / "game", None, None)
                I.prune_installed(root, "cur", linked)
                self.assertEqual(sorted(o.name for o in root.iterdir()), ["b", "c", "cur", "d", "old"])
            finally:
                os.rmdir(link)   # the junction only

    @unittest.skipUnless(os.name == "nt", "windows-only: junctions (cmd mklink) and kernel32")
    def test_main_builds_and_checks_a_key_once_then_only_points_the_junctions(self):
        import os
        from unittest import mock
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            put(tmp / "game", {".build.info": b"v1"})
            put(tmp / "built", {top + "/f": b"img" for top in I.IMAGES})
            key, made = ["k1"], []
            args = ["--game", str(tmp / "game"), "--data", str(tmp / "proj"), "--cache", str(tmp / "cache"),
                    "--link", str(tmp / "mod")]
            with mock.patch.dict(os.environ, {"PD2R_MXL": str(tmp), "PD2R_ESRGAN": str(tmp / "x.exe")}),                     mock.patch.object(I, "maps", return_value=[]),                     mock.patch.object(I, "cache_key", side_effect=lambda *a: key[0]),                     mock.patch.object(I, "pd2r_names", side_effect=lambda m, d: m),                     mock.patch.object(I, "d2r_extract", return_value={}) as extract,                     mock.patch.object(I, "build", return_value=tmp / "built") as build,                     mock.patch.object(I, "check_against_git", return_value=[t + "/f" for t in I.IMAGES]) as git,                     mock.patch.object(I, "point", side_effect=lambda *a, f=I.point: made.append(f(*a)) or made[-1]):
                I.main(args)
                I.main(args)   # the same key: no build, no check, no CASC read, the junctions current
                self.assertEqual((build.call_count, git.call_count, extract.call_count), (1, 1, 1))
                self.assertEqual(made, [2, 0])
                key[0] = "k2"
                I.main(args)
                self.assertEqual((build.call_count, git.call_count, made[-1]), (2, 2, 2))   # re-pointed
            self.assertEqual(os.path.realpath(tmp / "mod" / I.IMAGES[0]), os.path.realpath(tmp / "cache/installed/k2" / I.IMAGES[0]))
            for top in I.IMAGES:
                I.unlink(tmp / "mod" / top)

    @unittest.skipUnless(os.name == "nt", "windows-only: read-only bit and junctions (cmd mklink)")
    def test_unlink_removes_read_only_copies_and_leaves_a_junction_target(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            keep = tmp / "cache"
            put(keep, {"f": b"k"})
            os.chmod(keep / "f", stat.S_IREAD)
            copy = tmp / "mod" / "copy"
            put(copy, {"sub/a.model": b"x"})
            os.chmod(copy / "sub/a.model", stat.S_IREAD)
            subprocess.run(["cmd", "/c", "mklink", "/J", str(copy / "link"), str(keep)], check=True, capture_output=True)
            I.unlink(copy)
            self.assertFalse(copy.exists())
            self.assertEqual((keep / "f").read_bytes(), b"k")
            os.chmod(keep / "f", stat.S_IWRITE)

    @unittest.skipUnless(os.name == "nt", "windows-only: junctions (cmd mklink) and kernel32")
    def test_point_junctions_each_image_folder_and_unlink_keeps_the_target(self):
        with tempfile.TemporaryDirectory() as tmp:
            a, b, mod = Path(tmp) / "a", Path(tmp) / "b", Path(tmp) / "mod"
            for s in (a, b):
                put(s, {top + "/f": s.name.encode() for top in I.IMAGES})
            put(mod, {"hd/env/model/pd2r25d/old_copy": b"x"})   # an older install's real folder
            self.assertEqual(I.point(a, mod), 2)
            self.assertEqual(I.point(a, mod), 0)   # current: nothing to do
            self.assertTrue((mod / I.IMAGES[0]).is_junction())
            self.assertEqual((mod / I.IMAGES[0] / "f").read_bytes(), b"a")
            self.assertEqual(I.point(b, mod), 2)
            self.assertEqual((mod / I.IMAGES[1] / "f").read_bytes(), b"b")
            for top in I.IMAGES:
                I.unlink(mod / top)
                self.assertFalse((mod / top).exists())
                self.assertEqual((b / top / "f").read_bytes(), b"b")


    @unittest.skipUnless(os.name == "nt", "windows-only: junctions (cmd mklink)")
    def test_a_refused_switch_of_either_root_leaves_both_where_they_were(self):
        from unittest import mock
        real = subprocess.run
        for refuse in (1, 2):   # the model root's mklink, then the texture root's
            for before in ("junction", "copy"):
                with self.subTest(refuse=refuse, before=before), tempfile.TemporaryDirectory() as tmp:
                    a, b, mod = Path(tmp) / "a", Path(tmp) / "b", Path(tmp) / "mod"
                    for s in (a, b):
                        put(s, {top + "/f": s.name.encode() for top in I.IMAGES})
                    if before == "junction":
                        I.point(a, mod)
                    else:   # an older install's real folders
                        put(mod, {top + "/f": b"copy" for top in I.IMAGES})
                    calls = []

                    def run(cmd, *args, **kw):
                        calls.append(cmd)
                        if len(calls) == refuse:
                            return subprocess.CompletedProcess(cmd, 1, "", "refused")
                        return real(cmd, *args, **kw)
                    with mock.patch.object(I.subprocess, "run", side_effect=run), self.assertRaises(SystemExit):
                        I.point(b, mod)
                    for top in I.IMAGES:
                        self.assertEqual((mod / top / "f").read_bytes(), b"a" if before == "junction" else b"copy")
                        self.assertFalse(os.path.lexists(mod / (top + I.ASIDE)))
                        self.assertEqual((b / top / "f").read_bytes(), b"b")
                    self.assertEqual(I.point(b, mod), 2)   # then a switch that works moves both
                    for top in I.IMAGES:
                        self.assertEqual(os.path.realpath(mod / top), os.path.realpath(b / top))
                        self.assertFalse(os.path.lexists(mod / (top + I.ASIDE)))
                        I.unlink(mod / top)
                    self.assertEqual((a / I.IMAGES[0] / "f").read_bytes(), b"a")


class DefaultCacheTests(unittest.TestCase):
    def test_explicit_then_shared_then_checkout(self):
        from unittest import mock
        own = str(I.ROOT / ".cache" / "25d")
        for env, want in (({}, own), ({"PD2R_CACHE": ""}, own),
                          ({"PD2R_CACHE": "shared"}, os.path.join("shared", "25d")),
                          ({"PD2R_25D_CACHE": "mine", "PD2R_CACHE": "shared"}, "mine")):
            with mock.patch.dict(os.environ, env):
                for k in {"PD2R_25D_CACHE", "PD2R_CACHE"} - env.keys():
                    os.environ.pop(k, None)
                self.assertEqual(I.default_cache(), want)

if __name__ == "__main__":
    unittest.main()
