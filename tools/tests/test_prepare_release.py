import importlib.util
import json
import shutil
import subprocess
from pathlib import Path
import re
import sys
import tempfile
import tomllib
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import prepare_release
from prepare_release import prepare


class PrepareRelease(unittest.TestCase):
    def test_only_pinned_project_recap_can_be_staged(self):
        repo = Path(__file__).resolve().parents[2]
        manifest = json.loads((repo / "companions/manifest.json").read_text("utf-8"))
        prepare_release.verify_recap(repo, manifest)
        for pin in ("death_recap_sha256", "death_recap_layout_sha256"):
            with self.assertRaisesRegex(ValueError, "mismatched Death Recap"):
                prepare_release.verify_recap(repo, manifest | {pin: "0" * 64})
        manifest["companions"].append({"files": {"death-recap.dll": prepare_release.RECAP_TARGET}})
        with self.assertRaisesRegex(ValueError, "single project Death Recap"):
            prepare_release.verify_recap(repo, manifest)

    def test_unverified_filter_cannot_enter_either_distribution(self):
        for key in ("companions", "project_files"):
            manifest = json.loads((Path(__file__).resolve().parents[2] / "companions/manifest.json").read_text("utf-8"))
            target = {"candidate": "d2rloader/plugins/Pyre-LootFilter.dll"}
            if key == "companions":
                manifest[key].append({"files": target})
            else:
                manifest[key].update(target)
            with self.assertRaisesRegex(ValueError, "legacy filter conflicts"):
                prepare_release.filter_lookups(manifest)

    def test_filter_must_be_the_single_reviewed_project_file(self):
        repo = Path(__file__).resolve().parents[2]
        manifest = json.loads((repo / "companions/manifest.json").read_text("utf-8"))
        self.assertEqual(manifest["loot_filter_sha256"], "09271c0827567a0f5aa2318c02fb7fa408c76f96fb67dd210ec0aef93ffd2dbe")
        self.assertEqual(prepare_release.FILTER_PARTICLES, {
            "data/hd/vfx/particles/pd2r_private/beam.particles":
                "8d1652818037d38dc10aa023b48d882a4464ec3cc427391bf8ac9306a9db2f9e",
            "data/hd/vfx/particles/pd2r_private/aura_fanatic_fade.particles":
                "4bd7e4304fe40be7fa370125f7efa8db11faa013ee754e12008ca5c2d0182884",
        })
        tracked = subprocess.run(["git", "-C", str(repo), "ls-files", "--error-unmatch",
                                  prepare_release.FILTER_SOURCE,
                                  *(f"files/{rel}" for rel in prepare_release.FILTER_PARTICLES)],
                                 capture_output=True, text=True)
        if tracked.returncode != 0:
            self.fail(f"filter DLL or particle graphs are not tracked in git: {tracked.stderr.strip()}")
        preserve = tomllib.loads((repo / "release.toml").read_text("utf-8"))["package"]["preserve"]
        presets = list((repo / "companions/config/filter").glob("*.json"))
        self.assertEqual(len(presets), 7)
        for preset in presets:
            self.assertIn(f"d2rloader/config/filter/{preset.name}", preserve)
        prepare_release.verify_filter(repo, manifest)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            dll = root / prepare_release.FILTER_SOURCE
            dll.parent.mkdir(parents=True)
            for data in (None, b"wrong"):
                if data:
                    dll.write_bytes(data)
                with self.assertRaisesRegex(ValueError, "mismatched loot filter"):
                    prepare_release.verify_filter(root, manifest)
            shutil.copy2(repo / prepare_release.FILTER_SOURCE, dll)
            for rel in prepare_release.FILTER_PARTICLES:
                dst = root / "files" / rel
                dst.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(repo / "files" / rel, dst)
            prepare_release.verify_filter(root, manifest)
            for rel in prepare_release.FILTER_PARTICLES:
                dst = root / "files" / rel
                original = dst.read_bytes()
                dst.unlink()
                with self.assertRaisesRegex(ValueError, "particle graph"):
                    prepare_release.verify_filter(root, manifest)
                dst.write_bytes(b"wrong")
                with self.assertRaisesRegex(ValueError, "particle graph"):
                    prepare_release.verify_filter(root, manifest)
                dst.write_bytes(original)
        manifest["companions"][0]["files"]["old.dll"] = prepare_release.FILTER_TARGET.upper()
        with self.assertRaisesRegex(ValueError, "exactly one"):
            prepare_release.verify_filter(repo, manifest)

    def test_a_repair_keeps_what_the_options_rows_write(self):  # #3861
        # A row "<plugin>/<key>" is saved by its plugin in d2rloader/config/<plugin>.toml: that file is the player's (preserve), or
        # the settings host keeps the row's choice. Reticle Overlay ships off for loader 1.4 (#2726): a Repair is the way back.
        repo = Path(__file__).resolve().parents[2]
        layouts = repo / "files/data/global/ui/layouts"
        rows = set(re.findall(r'"Row ([a-z-]+/[a-z0-9_-]+)"', "".join(
            (layouts / name).read_text("utf-8-sig") for name in ("gameplayoptionspanelhd.json", "aa-settings-host/lootfilterhd.json"))))
        kept = set(re.findall(r'^\t"([a-z-]+/[a-z0-9_-]+)",$', (repo / "plugin/settings-host/choices.h").read_text("utf-8"), re.M))
        preserve = tomllib.loads((repo / "release.toml").read_text("utf-8"))["package"]["preserve"]
        files = {row: f"d2rloader/config/{row.split('/')[0]}.toml" for row in rows}
        self.assertEqual({row for row in rows if files[row] not in preserve} - kept, {"controller-qol-updates/aim_overlay_enabled"})
        self.assertEqual(len(kept), 6)
        self.assertLessEqual(kept, rows)
        # League checks every managed file before Play, and this one holds compatibility settings
        self.assertNotIn("d2rloader/config/controller-qol-updates.toml", preserve)

    def test_packaging_uses_a_seed_copy_and_keeps_sources_and_notes(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "mod.json").write_text(json.dumps({"version": "0.2.5-alpha"}))
            original = "# Changelog\n\n### 0.2.4-alpha (2026-11-22)\n\n- Previous fix.\n"
            (root / "CHANGELOG.md").write_text(original)
            (root / "release.toml").write_text('[repos]\nchangelog = "CHANGELOG.md"\nfragments = "changelog.d"\n[stage]\nnotes = "release/notes/{version}.md"\n')
            (root / "changelog.d").mkdir()
            fragment = root / "changelog.d/1-fix.md"
            fragment.write_text("- New fix (#1).\n")
            config = tomllib.loads(prepare(root).read_text())
            seed = (root / config["repos"]["changelog"]).read_text()
            self.assertIn("### 0.2.5-alpha (", seed)
            self.assertIn(original[original.index("### "):], seed)
            self.assertEqual((root / "CHANGELOG.md").read_text(), original)
            self.assertEqual(fragment.read_text(), "- New fix (#1).\n")
            self.assertEqual((root / config["repos"]["fragments"] / fragment.name).read_text(), fragment.read_text())
            self.assertNotEqual(config["repos"]["fragments"], "changelog.d")
            self.assertEqual(config["stage"]["notes"], "release/notes/{version}.md")

    def test_both_modes_load_in_the_pinned_toolkit(self):
        repo = Path(__file__).resolve().parents[2]
        # uncached and by path: other tests leave a different toolkit or release_config behind
        spec = importlib.util.spec_from_file_location(
            "pinned_release_config", __import__("pd2_table").toolkit.__wrapped__(repo) / "release" / "release_config.py")
        release_config = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(release_config)
        if "packs" not in release_config.DEFAULTS:
            self.skipTest("no toolkit: toolkit older than the pin (no [packs]): set D2R_TOOLKIT to the pinned checkout")
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for name in ("mod.json", "CHANGELOG.md", "release.toml"):
                shutil.copy2(repo / name, root / name)
            (root / "companions").mkdir()
            shutil.copy2(repo / "companions/manifest.json", root / "companions")
            for rel in (prepare_release.FILTER_SOURCE, prepare_release.RECAP_SOURCE, "files/" + prepare_release.RECAP_LAYOUT,
                        *(f"files/{p}" for p in prepare_release.FILTER_PARTICLES)):
                (root / rel).parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(repo / rel, root / rel)
            (root / "changelog.d").mkdir()
            (root / "changelog.d/2427-content-packs.md").write_text("- Packs.\n")
            (root / "changelog.d/1-fix.md").write_text("- Fix.\n")
            packs = release_config.load(prepare(root))
            staged = json.loads((root / packs["stage"]["companions_manifest"]).read_text("utf-8"))
            original = json.loads((repo / "companions/manifest.json").read_text("utf-8"))
            tables = {"armor", "weapons", "misc", "itemtypes", "skills", "itemstatcost"}
            excel = {f"data/global/excel/{name}.txt" for name in tables}
            sounds = {f"data/hd/global/sfx/item/Filter{i:02}.flac" for i in range(1, 17)}
            particles = set(prepare_release.FILTER_PARTICLES)
            self.assertEqual(staged["project_files"], {
                **original["project_files"],
                **{f"out/{p}": p for p in excel},
                **{f"out/{p}": p for p in sounds},
                **{f"out/{p}": p for p in particles},
            })
            self.assertEqual(staged["companions"], original["companions"])
            self.assertTrue((excel | sounds | particles).isdisjoint(packs["package"]["preserve"]))
            self.assertEqual((packs["packs"]["fallback"], packs["catalog"]["min_launcher_version"]), ("core", "0.2.1"))
            self.assertIs(packs["packs"]["complete_archive"], True)   # the README's manual install
            self.assertIn("2427-content-packs.md", [f.name for f in (root / packs["repos"]["fragments"]).iterdir()])
            legacy = release_config.load(prepare(root, packs=False))
            self.assertEqual((legacy["packs"]["fallback"], legacy["packs"]["groups"]), ("", []))
            self.assertEqual(legacy["catalog"]["min_launcher_version"], "0.1.9")   # schema 3, exact loader versions
            self.assertEqual(legacy["catalog"]["loader_versions"], ["1.4.0-beta"])
            self.assertEqual(legacy["d2rloader"]["version"], "1.4.0-beta")   # the loader_from_game pin's label
            self.assertEqual([f.name for f in (root / legacy["repos"]["fragments"]).iterdir()], ["1-fix.md"])
            self.assertEqual({k: v for k, v in legacy.items() if k != "repos"},
                             {k: v for k, v in packs.items() if k not in ("repos", "packs", "catalog")}
                             | {"packs": legacy["packs"], "catalog": {**packs["catalog"], "min_launcher_version": "0.1.9"}})


class ReleasePr(unittest.TestCase):
    """--bump and --detect (#2447) on a copy of this repository's version sites, changelog and release.toml."""
    repo = Path(__file__).resolve().parents[2]

    def setUp(self):
        self.root = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.root, ignore_errors=True)
        names = {p for p, *_ in prepare_release.SITES} | {"CHANGELOG.md", "release.toml", "companions/manifest.json", prepare_release.FILTER_SOURCE}
        names.update((prepare_release.RECAP_SOURCE, "files/" + prepare_release.RECAP_LAYOUT))
        names.update(f"files/{p}" for p in prepare_release.FILTER_PARTICLES)
        for name in names:
            (self.root / name).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(self.repo / name, self.root / name)
        (self.root / "changelog.d").mkdir()
        self.old = json.loads((self.root / "mod.json").read_text("utf-8"))["version"]

    def fragment(self, name, text):
        (self.root / "changelog.d" / name).write_text(text, "utf-8")

    def bump(self, bump="patch", **kw):
        return prepare_release.prepare_pr(self.root, bump, "2026-12-02", is_published=lambda v: v == self.old, **kw)

    def git(self, *args):
        return subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@t", *args], cwd=self.root,
                              check=True, capture_output=True, text=True).stdout

    def files(self):
        return {p: p.read_bytes() for p in self.root.rglob("*") if p.is_file() and "dist" not in p.parts}

    def test_next_version(self):
        nv = prepare_release.next_version
        self.assertEqual([nv("0.3.1-alpha", b) for b in ("patch", "minor", "major")],
                         ["0.3.2-alpha", "0.4.0-alpha", "1.0.0-alpha"])
        self.assertEqual(nv("0.3.1-alpha", "1.0.0"), "1.0.0")
        with self.assertRaises(ValueError):
            nv("0.3.1-alpha", "huge")

    def test_dry_run_changes_nothing(self):
        self.fragment("1-fix.md", "- Fixed it (#1).\n")
        before = self.files()
        plan = self.bump(dry_run=True)
        self.assertEqual(plan["folded"], ["1-fix.md"])
        self.assertIn("mod.json", plan["files"])
        self.assertEqual(before, self.files())

    def test_bump_folds_drafts_notes_and_reruns_into_the_same_section(self):
        self.fragment("1-fix.md", "#### Changed\n\n- Fixed the [boss](https://example.com) (#1).\n")
        v = self.bump()["version"]
        self.assertNotEqual(v, self.old)
        found = prepare_release.site_versions(lambda p: (self.root / p).read_text("utf-8"))
        self.assertEqual(set().union(*found.values()), {v, v.split("-")[0]})
        self.assertEqual(list((self.root / "changelog.d").iterdir()), [])
        log = (self.root / "CHANGELOG.md").read_text("utf-8")
        self.assertIn(f"### {v} (2026-12-02)", log)
        self.assertIn("(#1)", log)   # the changelog keeps issue numbers
        notes = (self.root / "release/notes" / f"{v}.md").read_text("utf-8")
        self.assertEqual(notes, "## Changed\n\n- Fixed the boss.\n")
        self.assertFalse((self.root / "docs/release-notes").exists())   # one notes tree (#2871)
        (self.root / "release/notes" / f"{v}.md").write_text("Edited by hand.\n", "utf-8")
        self.fragment("2-late.md", "#### Changed\n\n- Late fix (#2).\n")
        self.assertEqual(self.bump("patch")["version"], v)   # unpublished: kept, not bumped twice
        log = (self.root / "CHANGELOG.md").read_text("utf-8")
        self.assertEqual(log.count(f"### {v} "), 1)
        self.assertIn("- Late fix (#2).", log)
        self.assertEqual((self.root / "release/notes" / f"{v}.md").read_text("utf-8"), "Edited by hand.\n")
        with self.assertRaises(ValueError):
            self.bump("9.9.9")   # another version while this one is unpublished

    def test_refuses_published_versions_and_leaky_notes(self):
        self.fragment("1-fix.md", "- Fixed it (#1).\n")
        with self.assertRaises(ValueError):
            prepare_release.prepare_pr(self.root, self.old, "2026-12-02", is_published=lambda v: True)
        v = prepare_release.next_version(self.old, "patch")
        (self.root / "release/notes").mkdir(parents=True, exist_ok=True)
        (self.root / "release/notes" / f"{v}.md").write_text("- Fixed it (#1).\n", "utf-8")
        with self.assertRaises(ValueError):
            self.bump()

    def test_detect(self):
        detect = lambda base, **kw: prepare_release.release_version(  # noqa: E731
            self.root, base, is_published=lambda v: v == self.old, **kw)
        self.git("init", "-q", "-b", "main")
        self.git("add", "-A")
        self.git("commit", "-qm", "base")
        with self.assertRaises(ValueError):
            detect("HEAD")   # nothing bumped
        self.git("switch", "-qc", "next")
        self.fragment("1-fix.md", "- Fixed it (#1).\n")
        v = self.bump()["version"]
        shutil.rmtree(self.root / "dist")
        self.git("add", "-A")
        self.git("commit", "-qm", f"chore(release): prepare PD2R {v}")
        self.assertEqual(detect("HEAD~1"), v)
        # the promotion: a merge commit on main, detected against its first parent
        self.git("switch", "-q", "main")
        self.git("merge", "-q", "--no-ff", "-m", "Merge next", "next")
        self.assertEqual(detect("HEAD^1"), v)
        with self.assertRaisesRegex(ValueError, "already published"):   # its tag exists: never again
            prepare_release.release_version(self.root, "HEAD^1", is_published=lambda _: True)
        self.git("switch", "-q", "next")
        self.fragment("2-late.md", "- Late (#2).\n")
        self.git("add", "-A")
        self.git("commit", "-qm", "late ticket")
        with self.assertRaisesRegex(ValueError, "unreleased fragments"):   # stale: prepare again
            detect("HEAD~2")
        self.bump()   # main has v but its release failed: the fix keeps the version and is a release again
        shutil.rmtree(self.root / "dist")
        self.git("add", "-A")
        self.git("commit", "-qm", "prepare again")
        self.assertEqual(detect("main"), v)

    def test_draft_notes_refuse_what_they_cannot_strip(self):
        self.fragment("1-fix.md", "- Fixed bug #12b.\n")
        with self.assertRaisesRegex(ValueError, "drafted"):
            self.bump()
        self.assertTrue((self.root / "changelog.d/1-fix.md").is_file())   # nothing written

    def test_draft_notes_keep_the_thanks_without_the_issue(self):  # #4024
        notes = prepare_release.player_notes("- One (#1, thanks @name)\n- Two (#2, #3, thanks @name).\n- Three (#4)\n")
        self.assertEqual(notes, "- One (thanks @name)\n- Two (thanks @name).\n- Three\n")

    def test_release_pr_workflow_never_publishes(self):
        text = (self.repo / ".github/workflows/release-pr.yml").read_text("utf-8")
        for word in ("gh release", "git tag", "github_release.py", "stage.py", "LAUNCHER_FEED_TOKEN"):
            self.assertNotIn(word, text)
        self.assertNotIn("--force", text)   # a rerun keeps the release branch's hand edits
        self.assertIn("shell: bash", text)   # pipefail: a refused preparation fails the job


if __name__ == "__main__":
    unittest.main()
