"""tools/native_lava_maps.py: nothing is written through a link, a rerun starts from the painted map, a missing input. No game data."""
import os
import subprocess
import sys
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from io import StringIO
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import native_lava_maps as N  # noqa: E402

BIN, RECORDS = N.rec.LOD_DESC, N.rec.RECORDS
MODEL = "hd/env/model/pd2r_lava/lava1/a_lod0.model"


def tree(root: Path, files: dict) -> Path:
    for rel, body in files.items():
        (root / rel).parent.mkdir(parents=True, exist_ok=True)
        (root / rel).write_text(body)
    return root


def read(root: Path) -> dict:
    return {f.relative_to(root).as_posix(): f.read_text() for f in root.rglob("*") if f.is_file()}


class NativeLavaMaps(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        self.records = N.rec.text([{"path": "data/hd/env/model/pd2r25d/x.model"}])
        self.painted = {**dict.fromkeys(N.PRESETS, "painted"), BIN: "bin"}
        self.source = tree(self.tmp / "source", self.painted)
        self.overlay = tree(self.tmp / "overlay", {
            **dict.fromkeys(N.PRESETS, "lava"), BIN: "bin+", MODEL: "m", "done": "",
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
        self.assertEqual((mod / N.PRESETS[0]).read_text(), "lava")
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
        self.assertFalse(any((mod / d).exists() for d in N.OWN))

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
            N.restore(mod, self.source)
            self.assertEqual(read(mod), before)
            N.lay(self.overlay, mod)
            self.assertEqual(read(mod), {k: v for k, v in read(self.overlay).items() if k != "done"})

    def overlay_from(self, fits, dll=True):
        """overlay_of with a newer and an older export per map; `fits` names the ones the installed models came from."""
        exports = {m: [tree(self.tmp / age, {f"{m}_floor_atlas{x}": age for x in (".json", ".png")}) for age in ("newer", "older")]
                   for m in N.MAPS}
        lib = tree(self.tmp / "lib", {"CascLib.dll": ""}) / ("CascLib.dll" if dll else "none.dll")

        def floor(_name, _mod, export):
            if export.name not in fits:
                raise AssertionError("a floor triangle has no tile")
            return mock.Mock()

        def build(out, _mod, _game, _toolkit, _rows, chosen):
            tree(out, {"from": " ".join(e.name for e in chosen.values())})

        with mock.patch.object(N, "inputs", return_value=({}, exports)), mock.patch.object(N, "key_of", return_value="k"), \
                mock.patch.object(N, "CACHE", self.tmp / "cache"), mock.patch.object(N, "build", build), \
                mock.patch("native_lava.Floor", floor), mock.patch.dict(os.environ, MODKIT_CASCLIB=str(lib)):
            return (N.overlay_of(self.tmp, self.tmp, self.tmp) / "from").read_text()

    def test_a_newer_export_that_does_not_fit_is_passed_over(self):
        self.assertEqual(self.overlay_from({"older"}), "older older older")
        self.assertEqual(self.overlay_from({}, dll=False), "older older older")      # finished: neither read nor built again

    def test_no_fitting_export_or_no_casclib_is_a_missing_input(self):
        with self.assertRaisesRegex(N.Missing, "fits the installed lava1, lava3, lava5"):
            self.overlay_from({})
        with self.assertRaisesRegex(N.Missing, "no CascLib"):
            self.overlay_from({"newer"}, dll=False)

    def test_a_missing_input_keeps_the_paint_but_stops_a_release(self):
        mod = tree(self.tmp / "mod", self.painted)
        game = tree(self.tmp / "game", {".build.info": ""})
        no_export = mock.patch.object(N, "inputs", side_effect=N.Missing("no export of lava1"))
        for folder, inputs in ((self.tmp / "no-game", mock.patch.object(N, "inputs")), (game, no_export)):
            args = [str(mod), "--game", str(folder)]
            with inputs, mock.patch.dict(os.environ), redirect_stdout(StringIO()) as out, redirect_stderr(StringIO()) as err:
                self.assertEqual(N.main(args), 0)
                self.assertEqual(N.main([*args, "--require"]), 1)
            self.assertEqual(len([x for x in out.getvalue().splitlines() if x.startswith("native lava")]), 1)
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
