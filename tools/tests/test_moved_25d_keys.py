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


class MovedKeysTests(unittest.TestCase):
    @unittest.skipUnless(sys.version_info[:2] == (3, 13), "the keys hold the Python minor version: made on 3.13")
    def test_the_committed_pairs_fit_the_key_code(self):
        rec = json.loads(K.FILE.read_text("utf-8"))
        if rec["keys"]:
            self.assertEqual(K.probe(I), rec["probe"],
                             "2.5D cache keys moved: every install would now build all maps again. If the images stay the same, "
                             'remake the pairs with tools/moved_25d_keys.py; if the maps must change, empty "keys" in ' + K.FILE.name)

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
                got = K.pairs(I, old, {}, {}, b"")
            self.assertEqual(got, {"new tree": "tree", "new bin": "bin", "new lit " + sha: "lit " + sha})   # s1 did not move


if __name__ == "__main__":
    unittest.main()
