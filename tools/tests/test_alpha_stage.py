"""tools/alpha_stage.py: the Alpha League profile from the same verified release, on disposable fixtures (#3473)."""
import hashlib
import json
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import alpha_stage as al  # noqa: E402

TOML = b"""[d2rcore.save_format]
mode = "extended"

[d2rcore.stash]
add_shared_tabs = 19
set_materials_limit = 255

[d2rloader.advanced]
entity_pool_mb = 2040
"""
FILES = {
    "PD2Resurrected.mpq/data/global/excel/armor.txt": (b"name\tcode\r\n" * 300, "managed"),
    "PD2Resurrected.mpq/data/hd/empty.json": (b"", "managed"),
    "PD2Resurrected.mpq/modinfo.json": (al.modinfo("PD2Resurrected"), "managed"),
    "modinfo.json": (al.modinfo("PD2Resurrected"), "managed"),
    "d2rloader/config/d2rloader.toml": (TOML, "shipped_default"),
    "d2rloader/config/pyre-lootfilter.toml": (b"[filter]\nenabled = true\n", "shipped_default"),
    "d2rloader/plugins/core-rules.dll": (b"MZ" + bytes(range(256)) * 8, "managed"),
    "d2rloader/metadata.json": (b'{"schemaVersion": 1}', "managed"),
    "LICENSE": (b"license", "managed"),
}
LOADER_BYTES = b"MZ official loader stand-in"


def sha(b: bytes) -> str:
    return hashlib.sha256(b).hexdigest()


def snapshot(d: Path) -> dict:
    return {p.relative_to(d).as_posix(): p.read_bytes() for p in d.rglob("*") if p.is_file()}


class AlphaStageTests(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.addCleanup(__import__("shutil").rmtree, self.tmp, ignore_errors=True)
        self.loader_pin = {"version": "1.4.0-beta", "file": "D2RLoader.exe", "size": len(LOADER_BYTES),
                           "sha256": sha(LOADER_BYTES)}
        p = mock.patch.object(al, "LOADER", self.loader_pin)
        p.start()
        self.addCleanup(p.stop)
        self.tree = self.tmp / "in" / "PD2Resurrected"
        for rel, (data, _) in FILES.items():
            (self.tree / rel).parent.mkdir(parents=True, exist_ok=True)
            (self.tree / rel).write_bytes(data)
        (self.tree / "d2rloader/patches").mkdir()
        self.loader = self.tmp / "loader" / "D2RLoader.exe"
        self.loader.parent.mkdir()
        self.loader.write_bytes(LOADER_BYTES)
        self.out = self.tmp / "out"
        self.write_manifest()

    def write_manifest(self, **change):
        files = [{"path": r, "size": len(d), "sha256": sha(d), "ownership": o, "pack": 0} for r, (d, o) in FILES.items()]
        cid = al.toolkit_release().content_id(files)
        man = {
            "schema_version": 4, "product_id": "pd2r", "release_id": "pd2r-0.9.0-alpha", "display_version": "0.9.0-alpha",
            "release_date": "2026-12-16", "status": "alpha", "release_notes": "notes", "min_launcher_version": "0.2.1",
            "install_root": "mods/PD2Resurrected",
            "packs": [{"name": "core", "content_id": cid, "archive": {
                "url": f"https://github.com/synpoox/pd2-resurrected/releases/download/v0.9.0-alpha/pack-{cid}.7z",
                "format": "7z", "size": 10, "sha256": sha(b"p"), "file_count": len(files),
                "total_size": sum(f["size"] for f in files)}}],
            "files": files, "empty_dirs": ["d2rloader/patches"],
            "compatibility": {"game_builds": [{"build": "3.4.95032", "platform": "windows_x64", "executable": "D2R.exe",
                                               "size": 5, "sha256": sha(b"game")}],
                              "loader_versions": ["1.4.0-beta"], "loader_builds": [self.loader_pin],
                              "required_settings": [{"file": "d2rloader/config/d2rloader.toml",
                                                     "key": "d2rcore.save_format.mode", "value": "extended"}]},
            "saves": {"folder": "PD2Resurrected", "save_breaking": False, "incompatibility_notice": None,
                      "save_format_version": 2},
        }
        man.update(change)
        self.manifest = self.tmp / "in" / "release-manifest.json"
        self.manifest.write_text(json.dumps(man), "utf-8")
        self.manifest_sha = sha(self.manifest.read_bytes())

    def run_stage(self):
        return al.stage(self.manifest, self.manifest_sha, self.tree, self.loader, self.out)

    def refused(self, text):
        before = snapshot(self.tmp / "in")
        with self.assertRaisesRegex(al.StageError, text):
            self.run_stage()
        self.assertFalse(self.out.exists(), "a refusal leaves no output")
        self.assertEqual(snapshot(self.tmp / "in"), before, "inputs untouched")

    def test_stages_the_same_build_as_pd2rleague(self):
        before, loader = snapshot(self.tmp / "in"), self.loader.read_bytes()
        path = self.run_stage()
        self.assertEqual(snapshot(self.tmp / "in"), before, "Standard tree and manifest untouched")
        self.assertEqual(self.loader.read_bytes(), loader)
        alpha = json.loads(path.read_bytes())
        self.assertEqual((alpha["product_id"], alpha["release_id"], alpha["install_root"], alpha["saves"]["folder"]),
                         ("pd2r-alpha", "pd2r-alpha-0.9.0-alpha", "mods/PD2RLeague", "PD2RLeague"))
        self.assertEqual(alpha["display_version"], "0.9.0-alpha")
        self.assertEqual(alpha["compatibility"]["loader_builds"], [self.loader_pin])
        self.assertEqual(alpha["compatibility"]["game_builds"][0]["build"], "3.4.95032")
        own = {f["path"]: f["ownership"] for f in alpha["files"]}
        self.assertEqual(own["d2rloader/config/d2rloader.toml"], "managed")
        self.assertEqual(own["d2rloader/config/pyre-lootfilter.toml"], "shipped_default")
        mod = self.out / "PD2RLeague"
        for rel, (data, _) in FILES.items():
            got = (mod / al.alpha_path(rel)).read_bytes()
            if rel in al.MODINFO:
                self.assertEqual(json.loads(got), {"name": "PD2RLeague", "savepath": "PD2RLeague/"})
            else:
                self.assertEqual(got, data, rel)
        self.assertFalse((mod / "PD2Resurrected.mpq").exists())
        self.assertTrue((mod / "d2rloader/patches").is_dir())
        self.assertTrue((self.out / "PD2RLeague-0.9.0-alpha.7z").is_file())
        pr = al.toolkit_release()
        self.assertEqual(pr.catalog_problems(alpha, man_bytes=path.read_bytes(),
                                             archive=self.out / "PD2RLeague-0.9.0-alpha.7z"), [])
        self.assertTrue(alpha["archive"]["url"].startswith("https://pd2r-alpha.invalid/"))

    def test_unexpected_file_refused(self):
        (self.tree / "d2rloader/plugins/extra.dll").write_bytes(b"x")
        self.refused("extra.dll: unexpected file")

    def test_unexpected_folder_refused(self):
        (self.tree / "d2rloader/plugins/sub").mkdir()
        self.refused("sub/: unexpected folder")

    def test_build_drift_refused(self):
        (self.tree / "d2rloader/plugins/core-rules.dll").write_bytes(b"MZ rebuilt")
        self.refused("core-rules.dll: size or SHA-256 differs")

    def test_player_edited_default_refused(self):
        (self.tree / "d2rloader/config/pyre-lootfilter.toml").write_bytes(b"[filter]\nenabled = false\n")
        self.refused("pyre-lootfilter.toml: size or SHA-256 differs")

    def test_missing_file_refused(self):
        (self.tree / "LICENSE").unlink()
        self.refused("LICENSE: missing")

    def test_link_refused(self):
        target = self.tmp / "elsewhere"
        target.mkdir()
        link = self.tree / "d2rloader/plugins/linked"
        if os.name == "nt":
            import _winapi
            _winapi.CreateJunction(str(target), str(link))
        else:
            link.symlink_to(target)
        self.refused("linked: link or junction")

    def test_manifest_hash_refused(self):
        self.manifest_sha = sha(b"another manifest")
        self.refused("not the bytes of --manifest-sha256")

    def test_other_loader_refused(self):
        self.loader.write_bytes(LOADER_BYTES + b"!")
        self.refused("not the official D2RLoader")

    def test_manifest_with_another_loader_pin_refused(self):
        self.write_manifest(compatibility={**json.loads(self.manifest.read_bytes())["compatibility"],
                                           "loader_versions": ["1.4.1"],
                                           "loader_builds": [{**self.loader_pin, "version": "1.4.1"}]})
        self.refused("does not pin exactly the official")

    def test_not_standard_refused(self):
        self.write_manifest(product_id="pd2r-alpha")
        self.refused("not a Standard PD2R manifest")

    def test_out_inside_repository_refused(self):
        self.out = al.ROOT / "dist" / "alpha-test"
        with self.assertRaisesRegex(al.StageError, "outside this repository"):
            self.run_stage()
        self.assertFalse(self.out.exists())

    def test_out_inside_game_folder_refused(self):
        game = self.tmp / "game"
        game.mkdir()
        (game / "D2R.exe").write_bytes(b"x")
        self.out = game / "mods" / "PD2RLeague-stage"
        with self.assertRaisesRegex(al.StageError, "inside a game folder"):
            self.run_stage()
        self.assertFalse(self.out.exists())

    def test_non_empty_out_refused(self):
        self.out.mkdir()
        (self.out / "keep.txt").write_text("player", "utf-8")
        with self.assertRaisesRegex(al.StageError, "not a new or empty folder"):
            self.run_stage()
        self.assertEqual((self.out / "keep.txt").read_text("utf-8"), "player")

    def test_crlf_modinfo_stages(self):
        # The published v0.8.1-alpha modinfo files: CRLF, 66 B, written out here rather than by al.modinfo.
        crlf = b'{\r\n  "name": "PD2Resurrected",\r\n  "savepath": "PD2Resurrected/"\r\n}'
        self.assertEqual(len(crlf), 66)
        with mock.patch.dict(FILES, {rel: (crlf, "managed") for rel in al.MODINFO}):
            for rel in al.MODINFO:
                (self.tree / rel).write_bytes(crlf)
            self.write_manifest(saves={"folder": "PD2Resurrected", "save_breaking": True,
                                       "incompatibility_notice": "Standard-only warning", "save_format_version": 2})
            data = self.run_stage().read_bytes()
        self.assertNotIn(b"\n ", data, "compact JSON")
        alpha = json.loads(data)
        self.assertEqual(alpha["saves"], {"folder": "PD2RLeague", "save_breaking": False,
                                          "incompatibility_notice": None, "save_format_version": 2})
        for rel in al.MODINFO:
            self.assertEqual(json.loads((self.out / "PD2RLeague" / al.alpha_path(rel)).read_bytes()),
                             {"name": "PD2RLeague", "savepath": "PD2RLeague/"})

    def test_bad_modinfo_refused_in_both_places(self):
        for rel in al.MODINFO:
            with self.subTest(rel=rel), mock.patch.dict(FILES, {rel: (b'{"name": "PD2Resurrected"}', "managed")}):
                (self.tree / rel).write_bytes(FILES[rel][0])
                self.write_manifest()
                self.refused(f"{rel} is not the Standard modinfo")
            (self.tree / rel).write_bytes(FILES[rel][0])

    def test_manifest_over_schema3_cap_refused(self):
        with mock.patch.object(al.toolkit_release(), "MAX_SCHEMA3_MANIFEST", 100):
            self.refused("over the launcher's schema 3 cap")


class ModinfoTests(unittest.TestCase):
    def test_semantic_check(self):
        name = "PD2Resurrected"
        self.assertIsNone(al.modinfo_problem(al.modinfo(name), name))
        self.assertIsNone(al.modinfo_problem(b'\xef\xbb\xbf{"savepath":"PD2Resurrected/",\r\n"name":"PD2Resurrected"}', name))
        cases = {
            b'{"name": "PD2Resurrected", "name": "PD2Resurrected", "savepath": "PD2Resurrected/"}': "duplicate",
            b'{"name": "PD2Resurrected", "savepath": "PD2Resurrected/", "extra": 1}': "not",
            b'{"name": ["PD2Resurrected"], "savepath": "PD2Resurrected/"}': "not",
            b'{"name": "PD2Resurrected", "savepath": "PD2Resurrected"}': "not",
            b'{"name": "PD2RLeague", "savepath": "PD2RLeague/"}': "not",
            b'["PD2Resurrected"]': "not",
            b'{"name": "PD2Resurrected",': "unreadable",
            b'\xff': "unreadable",
        }
        for data, why in cases.items():
            with self.subTest(data=data):
                self.assertIn(why, al.modinfo_problem(data, name) or "")



class LoaderTomlTests(unittest.TestCase):
    def test_the_official_loader_pin(self):
        self.assertEqual((al.LOADER["size"], al.LOADER["sha256"][:12]), (22834520, "ebca4731f2a9"))

    REQUIRED = [("d2rcore.save_format.mode", "extended")]

    def test_shipped_settings_are_safe(self):
        self.assertEqual(al.toml_problems(TOML, self.REQUIRED), [])

    def test_unsafe_or_unreadable_refused(self):
        cases = {
            b'[d2rloader.developer]\nenable_console = true\n': "d2rloader.developer",
            b'd2rloader.developer.enable_console = true\n': "enable_console",
            b'[d2rloader]\nlaunch_arguments = "-debug_mode"\n': "launch_arguments",
            b'[d2rloader.advanced]\ntrusted_mods = ["PD2RLeague"]\n': "trusted_mods",
            b'[d2rloader.advanced]\nallow_global_extensions = true\n': "allow_global_extensions",
            b'[d2rcore.debug]\nx = 1\n': "debug",
            b'[d2rcore.save_format]\nmode = "classic"\n': "not 'extended'",
            b'[d2rcore]\na = 1\na = 2\n': "unreadable",
            b'[other]\nx = 1\n': r"\[other\]",
        }
        for data, why in cases.items():
            with self.subTest(data=data):
                bad = al.toml_problems(data, self.REQUIRED)
                self.assertTrue(any(__import__("re").search(why, b) for b in bad), bad)


if __name__ == "__main__":
    unittest.main()
