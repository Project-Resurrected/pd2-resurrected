"""tools/standalone_package.py: the manifest check everywhere; the MPQ round trip where StormLib is built (#3237)."""
import hashlib
import importlib.util
import json
import random
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import pd2_table  # noqa: E402
import prepare_release  # noqa: E402
import standalone_package as sp  # noqa: E402

FILES = {
    "M.mpq/data/global/excel/big.txt": b"row\tvalue\r\n" * 20000,   # many sectors: they must all compress
    "M.mpq/data/hd/noise.bin": random.Random(1).randbytes(9000),
    "M.mpq/data/empty.txt": b"",
    "M.mpq/modinfo.json": b"{}",
    "modinfo.json": b'{"name":"M"}',
    "d2rloader/config/d2rloader.toml": b"[x]\n",
    "d2rloader/plugins/p.mpq": b"sidecar",
    "LICENSE": b"license",
}


def release(root: Path) -> tuple:
    tree = root / "M"
    for rel, data in FILES.items():
        (tree / rel).parent.mkdir(parents=True, exist_ok=True)
        (tree / rel).write_bytes(data)
    (tree / "d2rloader/patches").mkdir()
    manifest = root / "release-manifest.json"
    manifest.write_text(json.dumps({
        "install_root": "mods/M", "display_version": "1.0.0", "empty_dirs": ["d2rloader/patches"],
        "files": [{"path": r, "size": len(d), "sha256": hashlib.sha256(d).hexdigest()} for r, d in FILES.items()]}), "utf-8")
    return tree, manifest


def stage_tracked(tmp) -> tuple:
    """Stage the tracked release with stub plugins; return (staged, manifest, files, companions)."""
    repo = sp.ROOT
    kit = pd2_table.toolkit(repo)
    spec_cfg = importlib.util.spec_from_file_location("pinned_release_config_sp", kit / "release" / "release_config.py")
    release_config = importlib.util.module_from_spec(spec_cfg)
    spec_cfg.loader.exec_module(release_config)
    spec_stage = importlib.util.spec_from_file_location("pinned_stage_sp", kit / "release" / "stage.py")
    stage_mod = importlib.util.module_from_spec(spec_stage)
    spec_stage.loader.exec_module(stage_mod)
    companions = json.loads((repo / "companions/manifest.json").read_text("utf-8"))
    root = Path(tmp) / "project"
    root.mkdir()
    for name in ("mod.json", "CHANGELOG.md", "release.toml", "LICENSE"):
        shutil.copy2(repo / name, root / name)
    shutil.copytree(repo / "changelog.d", root / "changelog.d")
    shutil.copytree(repo / "companions/config", root / "companions/config")
    shutil.copy2(repo / "companions/manifest.json", root / "companions/manifest.json")
    for src in companions["project_files"]:
        (root / src).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(repo / src, root / src)
    tracked_data = [prepare_release.RECAP_LAYOUT, *prepare_release.filter_lookups(companions).values()]
    for rel in tracked_data:
        for dst in (root / "files" / rel, root / "out" / rel):
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(repo / "files" / rel, dst)
    cfg = release_config.load(prepare_release.prepare(root))
    for name in cfg["stage"]["plugins"]:
        dll = root / cfg["stage"]["plugin_build_dir"] / f"{name}.dll"
        dll.parent.mkdir(parents=True, exist_ok=True)
        dll.write_bytes(b"stub")
    (root / "generated/companions").mkdir(parents=True)
    staged = stage_mod.stage(root, Path(tmp) / "stage", cfg)
    preserve = {p.upper() for p in cfg["package"]["preserve"]}
    files = []
    for p in sorted(staged.rglob("*"), key=lambda q: q.relative_to(staged).as_posix()):
        if not p.is_file():
            continue
        rel = p.relative_to(staged).as_posix()
        files.append({
            "path": rel,
            "size": p.stat().st_size,
            "sha256": sp.sha256(p),
            "ownership": "shipped_default" if rel.upper() in preserve else "managed",
        })
    version = json.loads((repo / "mod.json").read_text("utf-8"))["version"]
    manifest = Path(tmp) / "release-manifest.json"
    manifest.write_text(json.dumps({
        "install_root": f"mods/{staged.name}",
        "display_version": version,
        "empty_dirs": [],
        "files": files,
    }), "utf-8")
    return staged, manifest, files, companions


class ManifestTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.tree, self.manifest = release(self.root)
        self.files = sp.read_manifest(self.manifest)[2]

    def test_the_tree_must_be_exactly_the_manifest(self):
        sp.check_tree(self.tree, self.files)
        (self.tree / "extra.d2s").write_bytes(b"x")
        with self.assertRaisesRegex(sp.PackageError, "extra"):
            sp.check_tree(self.tree, self.files)
        (self.tree / "extra.d2s").unlink()
        (self.tree / "LICENSE").write_bytes(b"LICENSE")   # same size, other bytes
        with self.assertRaisesRegex(sp.PackageError, "differs"):
            sp.check_tree(self.tree, self.files)

    def test_a_manifest_path_cannot_leave_the_output(self):
        man = json.loads(self.manifest.read_text("utf-8"))
        man["files"][0]["path"] = "../x"
        self.manifest.write_text(json.dumps(man), "utf-8")
        with self.assertRaisesRegex(sp.PackageError, "unsafe"):
            sp.read_manifest(self.manifest)

    def test_unsafe_version_duplicates_and_writable_members_are_refused(self):
        source = self.manifest.read_text("utf-8")
        for case in ("version", "duplicate", "writable"):
            man = json.loads(source)
            if case == "version":
                man["display_version"] = "bad/../../escape"
            elif case == "duplicate":
                man["files"].append(man["files"][0])
            else:
                next(f for f in man["files"] if f["path"].startswith("M.mpq/"))["ownership"] = "shipped_default"
            self.manifest.write_text(json.dumps(man), "utf-8")
            with self.assertRaises(sp.PackageError):
                sp.read_manifest(self.manifest)

    def test_the_limit_stays_below_mpq_v1(self):
        self.assertLess(sp.MAX_MPQ, sp.V1_LIMIT)
        with self.assertRaisesRegex(sp.PackageError, "below"):
            sp.build(self.tree, self.manifest, self.root / "out", self.root / "no.dll", sp.V1_LIMIT)

    def test_recap_dll_and_layout_must_match_and_be_managed(self):
        man = json.loads(self.manifest.read_text("utf-8"))
        pins = json.loads((sp.ROOT / "companions/manifest.json").read_text("utf-8"))
        dll = dict(path=sp.RECAP_TARGET, ownership="managed", sha256=pins["death_recap_sha256"])
        layout = dict(path="M.mpq/" + sp.RECAP_LAYOUT, ownership="managed", sha256=pins["death_recap_layout_sha256"])
        self.manifest.write_text(json.dumps(man | {"files": [dll, layout]}), "utf-8")
        sp.read_manifest(self.manifest)
        for files in ([dll], [dll, layout | {"sha256": "0" * 64}], [dll | {"ownership": "shipped_default"}, layout],
                      [dll, layout, {"path": "d2rloader/plugins/Death-Recap.dll"}]):
            self.manifest.write_text(json.dumps(man | {"files": files}), "utf-8")
            with self.assertRaisesRegex(sp.PackageError, "Death Recap"):
                sp.read_manifest(self.manifest)

    def test_filters_are_mutually_exclusive(self):
        man = json.loads(self.manifest.read_text("utf-8"))
        for dll in ("Pyre-LootFilter.dll", "LOOT-FILTER.dll"):
            man["files"].append({"path": "d2rloader/plugins/" + dll})
        self.manifest.write_text(json.dumps(man), "utf-8")
        with self.assertRaisesRegex(sp.PackageError, "two loot filters"):
            sp.read_manifest(self.manifest)

    def test_filter_requires_managed_copies_from_this_archive(self):
        man = json.loads(self.manifest.read_text("utf-8"))
        companions = json.loads((sp.ROOT / "companions/manifest.json").read_text("utf-8"))
        dll = dict(path=sp.FILTER_TARGET, ownership="managed", sha256=companions["loot_filter_sha256"])
        for edits in ({"sha256": "0" * 64}, {"ownership": "shipped_default"}):
            self.manifest.write_text(json.dumps(man | {"files": man["files"] + [dll | edits]}), "utf-8")
            with self.assertRaisesRegex(sp.PackageError, "managed loot filter"):
                sp.read_manifest(self.manifest)
        man["files"].append(dll)
        lookups = list(sp.filter_lookups(companions).values())
        self.assertTrue(set(prepare_release.FILTER_PARTICLES).issubset(lookups))
        for rel in lookups:
            for prefix in ("M.mpq/", ""):
                man["files"].append(dict(path=prefix + rel, size=1, sha256="a" * 64, ownership="managed"))
        self.manifest.write_text(json.dumps(man), "utf-8")
        sp.read_manifest(self.manifest)
        for rel in prepare_release.FILTER_PARTICLES:
            for target_path in (rel, "M.mpq/" + rel):
                rest = [f for f in man["files"] if f["path"] != target_path]
                entry = next(f for f in man["files"] if f["path"] == target_path)
                for edits in (None, {"ownership": "shipped_default"}, {"sha256": "b" * 64}):
                    entries = rest + ([] if edits is None else [entry | edits])
                    self.manifest.write_text(json.dumps(man | {"files": entries}), "utf-8")
                    with self.assertRaisesRegex(sp.PackageError, "filter lookup|writable"):
                        sp.read_manifest(self.manifest)


class TrackedStageTests(unittest.TestCase):
    def test_tracked_filter_dll_and_particle_graphs_stage(self):
        with tempfile.TemporaryDirectory() as tmp:
            staged, manifest, files, companions = stage_tracked(tmp)
            self.assertEqual(sp.sha256(staged / sp.FILTER_TARGET), companions["loot_filter_sha256"])
            by_path = {f["path"]: f for f in files}
            for rel, digest in prepare_release.FILTER_PARTICLES.items():
                self.assertEqual(sp.sha256(staged / rel), digest, rel)
                self.assertEqual(by_path[f"{staged.name}.mpq/{rel}"]["sha256"], digest, f"MPQ {rel}")
            sp.read_manifest(manifest)   # the staged tree passes the package manifest check


@unittest.skipUnless(sp.default_stormlib().is_file(), "trusted-tier: no StormLib DLL: set PD2R_STORMLIB")
class PackageTests(unittest.TestCase):
    def test_round_trip_and_size_limit(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            tree, manifest = release(root)
            out = root / "out"
            final = sp.build(tree, manifest, out, sp.default_stormlib())
            sevenzip = sp.toolkit_release().find_7z()
            subprocess.run([sevenzip, "x", "-y", f"-o{root / 'got'}", str(final)], check=True, stdout=subprocess.DEVNULL)
            mod = root / "got" / "M"
            for rel, data in FILES.items():
                if not rel.startswith("M.mpq/"):
                    self.assertEqual((mod / rel).read_bytes(), data, rel)
            self.assertTrue((mod / "d2rloader/patches").is_dir())
            self.assertTrue((mod / "INSTALL.md").is_file())
            self.assertTrue((mod / "M.mpq").is_file())
            self.assertLess((mod / "M.mpq").stat().st_size, 100_000)   # 240 KB of rows compressed past the first sector
            self.assertIn(final.name, (out / "SHA256SUMS").read_text("utf-8"))
            self.assertFalse((out / ".w").exists())
            with self.assertRaisesRegex(sp.PackageError, "limit"):
                sp.build(tree, manifest, out, sp.default_stormlib(), 1000)
            self.assertFalse(final.exists(), "a refused run leaves no archive from an earlier one")
            # the tracked release packs: loot filter DLL and particle graphs survive the real MPQ (#3478)
            (root / "src").mkdir()
            staged, manifest, files, companions = stage_tracked(root / "src")
            final = sp.build(staged, manifest, root / "tracked-out", sp.default_stormlib())
            subprocess.run([sevenzip, "x", "-y", f"-o{root / 'tracked'}", str(final)], check=True, stdout=subprocess.DEVNULL)
            mod = root / "tracked" / staged.name
            self.assertEqual(sp.sha256(mod / sp.FILTER_TARGET), companions["loot_filter_sha256"])
            expected_packed = {
                f["path"][len(f"{staged.name}.mpq/"):]: f
                for f in files if f["path"].startswith(f"{staged.name}.mpq/")
            }
            sp.verify_mpq(sp.load_stormlib(sp.default_stormlib()), mod / f"{staged.name}.mpq", expected_packed)
            for rel, digest in prepare_release.FILTER_PARTICLES.items():
                self.assertEqual(sp.sha256(mod / rel), digest, rel)
                self.assertEqual(expected_packed[rel]["sha256"], digest, f"MPQ {rel}")


if __name__ == "__main__":
    unittest.main()
