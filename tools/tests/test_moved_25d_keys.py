"""The moved 2.5D keys (#3629): the committed pairs fit the key code, and the tool pairs only equal inputs."""
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import moved_25d_keys as K  # noqa: E402
import pd2_25d_install as I  # noqa: E402


@unittest.skipUnless(I.FINE_KEYS, "PD2R_25D_FINE_KEYS=0 keys whole files; the pairs are for the fine keys")
class MovedKeysTests(unittest.TestCase):
    @unittest.skipUnless(sys.version_info[:2] == (3, 13), "the keys hold the Python minor version: made on 3.13")
    def test_the_committed_pairs_fit_the_key_code(self):
        self.assertEqual("\n".join(K.stale(I, json.loads(K.FILE.read_text("utf-8"))).values()), "")

    def test_an_edit_makes_only_the_kinds_it_moved_stale(self):
        with tempfile.TemporaryDirectory() as tmp:
            file = Path(tmp) / "moved.json"
            file.write_text('{"keys": {}, "probe": {}}', "utf-8")
            K.write(I, {kind: {f"new {kind}": f"old {kind}"} for kind in K.KINDS}, file)
            rec = json.loads(file.read_text("utf-8"))
            self.assertEqual(K.stale(I, rec), {})
            with mock.patch.dict(I.BIOME, {99: "act1_town"}), mock.patch.object(I, "IMAGE_CODE", ("maps",)):   # install's own code
                self.assertEqual(list(K.stale(I, rec)), ["tree"])
            used = I.code_used

            def light_edit(name, *a):
                return {k: f"{v} edited" if k == "pd2_25d_light.py:light" else v for k, v in used(name, *a).items()}
            with mock.patch.object(I, "code_used", light_edit):
                got = K.stale(I, rec)
                self.assertEqual(sorted(got), ["light", "tree"])
                self.assertIn("drop light", got["light"])
                self.assertIn("--kind light", got["light"])
                K.write(I, {"light": {}, "tree": {}}, file)   # `drop light tree`
                left = json.loads(file.read_text("utf-8"))
                self.assertEqual(K.stale(I, left), {})
            self.assertEqual(left["keys"], {**rec["keys"], "light": {}, "tree": {}})
            self.assertEqual(K.stale(I, left), {})   # a dropped kind is never stale

    def test_the_pairs_name_the_cached_steps_of_equal_inputs(self):
        with tempfile.TemporaryDirectory() as tmp:
            data, cache = Path(tmp) / "data", Path(tmp) / "cache"
            m = {"name": "pd2r25d/a.ds1", "dt1": [], "act": 4, "biome": "act4_lava", "level": 300, "stock_level": 104}

            def entry(key):
                (cache / "maps" / key / "out/export").mkdir(parents=True)
                (cache / "maps" / key / "out/1x").mkdir()
                (cache / "maps" / key / ".done").touch()
            with mock.patch.multiple(I, maps=lambda _d: [m], map_key=lambda *_: "s1", upscale_key=lambda *_: "up", art_key=lambda *_: None,
                                     step_key=lambda **_: "s4", light_key=lambda *a: "lit " + a[3], cache_key=lambda *_: "tree"):
                (cache / "installed/tree").mkdir(parents=True)
                (cache / "installed/tree" / I.MANIFEST).write_text(json.dumps({"checked": {I.S.LOD_DESC: "bin"}}), "utf-8")
                for key in ("s1", "up"):
                    entry(key)
                with self.assertRaisesRegex(SystemExit, "stage 4x step s4 is not cached"):
                    K.old_keys(I, data, {}, {}, b"", cache)
                entry("s4")
                sha = I.tree_sha(cache / "maps/s4/out")
                entry("lit " + sha)
                old = K.old_keys(I, data, {}, {}, b"", cache)
            self.assertEqual(old["maps"], {m["name"]: {"stage": "s1", "stage 4x sha": sha, "light": "lit " + sha}})
            with mock.patch.multiple(I, maps=lambda _d: [m], map_key=lambda *_: "s1", light_key=lambda *a: "new lit " + a[3],
                                     cache_key=lambda *_: "new tree", git_digests=lambda *_: {I.S.LOD_DESC: "new bin"}):
                want = {"tree": {"new tree": "tree"}, "bin": {"new bin": "bin"}, "stage": {}, "light": {"new lit " + sha: "lit " + sha}}
                self.assertEqual(K.pairs(I, old, {}, {}, b""), want)   # stage 1x did not move
                # inputs that differ between the two checkouts are refused, for the kinds they touch
                for patch, why, bad in (
                        (mock.patch.object(I.L, "read_overrides", return_value={"a": 2.0}), "light gains", ("light", "tree")),
                        (mock.patch.object(I, "code_of", lambda n: {n: "x"} if "light" in n else code_of(n)), "pd2_25d_light.py", ("light", "tree")),
                        (mock.patch.object(I, "LAMPS", data), "lamps", ("light", "tree")),
                        (mock.patch.object(I.A, "MANIFEST", I.L.OVERRIDES), "art manifest", ("tree",))):
                    code_of = I.code_of
                    with patch:
                        for kind in K.KINDS:
                            if kind in bad:
                                with self.assertRaisesRegex(SystemExit, f"{kind}: .*{why}.*drop {kind}"):
                                    K.pairs(I, old, {}, {}, b"", (kind,))
                            else:
                                self.assertEqual(K.pairs(I, old, {}, {}, b"", (kind,)), {kind: want[kind]})
                with self.assertRaisesRegex(SystemExit, "D2R build"):
                    K.pairs(I, old, {}, {}, b"another build", ("stage",))


if __name__ == "__main__":
    unittest.main()
