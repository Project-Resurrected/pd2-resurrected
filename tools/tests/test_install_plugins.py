"""install.ps1 installs our plugins mod-scoped and moves our old game-wide copies out (#1017, #1180)."""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import tomllib
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1]
SCRIPT = (TOOLS / "install.ps1").read_text(encoding="utf-8")
MOD = json.loads((TOOLS.parent / "mod.json").read_text(encoding="utf-8"))["name"]
sys.path.insert(0, str(TOOLS))
KIT = __import__("pd2_table").toolkit(TOOLS.parent)

# Stands in for `py` on PATH: logs each call, a base install resets both modinfo savepaths as modkit install does,
# and FAKE_FAIL makes the companions install or the 2.5D map link fail, or `modkit build` report a validation error or crash.
FAKE_PY = r"""
import json, os, sys
from pathlib import Path
a = sys.argv[1:]
a = a[1:] if a[:1] == ["-3"] else a
head = a[0] if a else ""
fail = os.environ.get("FAKE_FAIL", "")
def base_install():
    game = Path(a[a.index("--game") + 1])
    with open(os.environ["FAKE_LOG"], "a") as f:
        f.write("base install\n")
    root = game / "mods" / os.environ["FAKE_MOD"]
    for m in (root / "modinfo.json", root / (os.environ["FAKE_MOD"] + ".mpq") / "modinfo.json"):
        m.parent.mkdir(parents=True, exist_ok=True)
        m.write_text(json.dumps({"name": os.environ["FAKE_MOD"], "savepath": os.environ["FAKE_MOD"] + "/"}))
if head == "-c":  # the toolkit's move_retired: run it for real
    import subprocess
    sys.exit(subprocess.call([sys.executable, *a]))
elif head.endswith("install_target.py"):
    print("backup=" + os.environ["FAKE_BACKUP"])
    if os.environ.get("FAKE_SLOT"):
        print("slot=3")
elif head == "-m" and "install" in a:
    base_install()
elif a[:3] == ["-m", "modkit", "build"]:
    with open(os.environ["FAKE_LOG"], "a") as f:
        print("modkit", *a[2:3], *a[4:], file=f)  # the command without the data path
    if fail == "validate":
        print("validation: 1 errors, 0 need a plugin, 0 warnings")
        sys.exit(1)
    if fail == "crash":
        raise RuntimeError("validator crashed")
elif head.endswith("companions.py") and "install" in a:
    base_install()
    if not os.environ.get("HUD_OVERLAY"):
        import shutil
        mod = Path(a[a.index("--game") + 1]) / "mods" / os.environ["FAKE_MOD"]
        target = mod / "d2rloader/plugins/loot-filter.dll"
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile("plugin/loot-filter/loot-filter.dll", target)
    if os.environ.get("HUD_OVERLAY"):
        sys.path.insert(0, str(Path(head).parents[1]))
        from release.companions import overlay
        mod = Path(a[a.index("--game") + 1]) / "mods" / os.environ["FAKE_MOD"]
        overlay(Path.cwd(), mod, prune=True)
    sys.exit(1 if fail == "companions" else 0)
elif head.endswith("pd2_25d_install.py"):
    if "--unlink" in a:   # as the real one: MOD_DATA's image folder and files/data's
        import shutil
        for root in (Path(a[a.index("--unlink") + 1]), Path(a[a.index("--data") + 1]) / "files" / "data"):
            shutil.rmtree(root / "hd" / "env" / "model" / "pd2r25d", ignore_errors=True)
    with open(os.environ["FAKE_LOG"], "a") as f:
        print("2.5D --link" if "--link" in a else "2.5D --unlink", file=f)
elif head.endswith("link_maps.py"):
    with open(os.environ["FAKE_LOG"], "a") as f:
        print("2.5D link_maps", file=f)
    sys.exit(1 if fail == "maps" else 2 if fail == "nomaps" else 0)
"""


class KnownPlugins(unittest.TestCase):
    def test_loader_defaults_with_empty_companion_cache(self):
        sys.path.insert(0, str(KIT))
        from release.companions import overlay
        repo = TOOLS.parent
        data = json.loads((repo / "companions/manifest.json").read_text("utf-8"))
        self.assertEqual(data["loot_filter_tables"], ["armor", "weapons", "misc", "itemtypes", "skills", "itemstatcost"])
        self.assertFalse(any("loot filter" in c["name"].lower() for c in data["companions"]))
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "companions").mkdir()
            (root / "generated/companions").mkdir(parents=True)
            shutil.copyfile(repo / "companions/manifest.json", root / "companions/manifest.json")
            for src in data["project_files"]:
                (root / src).parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(repo / src, root / src)
            overlay(root, root / MOD)
            loader = root / MOD / "d2rloader"
            settings = tomllib.loads((loader / "config/d2rloader.toml").read_text("utf-8"))
            self.assertEqual(settings["d2rcore"]["stash"], dict(add_shared_tabs=19, set_materials_limit=255,
                                                               use_shared_gold_for_payments=False))
            self.assertEqual(settings["d2rcore"]["game_rules"]["shared_stash_gold_per_tab"], 25000000)
            self.assertEqual(settings["d2rcore"]["items"], dict(item_stat_ranges=True, floor_item_display_limit=64))
            config = loader / "config/d2rloader.toml"
            for choice in (32, 128):
                config.write_text(f"[d2rcore.items]\nfloor_item_display_limit = {choice}\n", "utf-8")
                overlay(root, root / MOD)
                upgraded = tomllib.loads(config.read_text("utf-8"))
                self.assertEqual(upgraded["d2rcore"]["items"], dict(item_stat_ranges=True, floor_item_display_limit=choice))
            self.assertTrue(settings["d2rcore"]["player"]["drop_mercenary_equipment_on_hire"])
            self.assertTrue(settings["d2rcore"]["gold"]["enabled"])
            self.assertEqual(settings["d2rloader"]["advanced"]["entity_pool_mb"], 2040)
            self.assertCountEqual([p.name for p in (loader / "plugins").glob("*.dll")],
                                  ["loot-filter.dll", "zz-death-recap.dll"])
            for source, target in data["project_files"].items():
                if source.startswith("plugin/death-recap/"):
                    self.assertEqual((loader.parent / target).read_bytes(), (repo / source).read_bytes())

    def test_death_recap_package_and_load_order(self):
        repo = TOOLS.parent
        data = json.loads((repo / "companions/manifest.json").read_text("utf-8"))
        self.assertFalse(any(c["name"] == "Death Recap" for c in data["companions"]))
        target = "d2rloader/plugins/zz-death-recap.dll"
        self.assertEqual(data["project_files"]["plugin/death-recap/death-recap.dll"], target)
        for name in ("LICENSE", "THIRD_PARTY_NOTICES.md"):
            self.assertEqual(data["project_files"]["plugin/death-recap/" + name], "licenses/death-recap/" + name)
        self.assertEqual(data["death_recap_layout_sha256"],
                         "7886f0a30448eb92ae2a5d6b7416c2a40b83594074992c9ba12f88095b45df3f")
        release = tomllib.loads((repo / "release.toml").read_text("utf-8"))
        peers = [f"d2rloader/plugins/{name}.dll" for name in release["stage"]["plugins"]]
        peers.extend(dst for c in data["companions"] for dst in c["files"].values() if dst.lower().endswith(".dll"))
        peers.extend(dst for dst in data["project_files"].values() if dst != target and dst.lower().endswith(".dll"))
        for peer in peers:
            self.assertLess(peer.casefold(), target.casefold())

    def test_buffhud_source_dll_and_stock_resources(self):
        root = TOOLS.parent
        data = json.loads((root / "companions/manifest.json").read_text("utf-8"))
        hud = next(c for c in data["companions"] if c["repo"] == "Pyre-Flies/d2rl-buff-hud")
        self.assertEqual(hud["sha256"], "f6f65a0d257fb95e9feaf1f997503fb200332d40febe20aa347f9a9341f283ea")
        self.assertEqual(hud["files"], {"d2rloader/plugins/d2rl-buffhud.mpq": "d2rloader/plugins/d2rl-buffhud.mpq"})
        release = tomllib.loads((root / "release.toml").read_text("utf-8"))
        self.assertEqual([p for p in release["stage"]["plugins"] if "buffhud" in p], ["d2rl-buffhud"])
        packs = [group["name"] for group in release["packs"]["groups"] if "d2rloader/plugins/d2rl-buffhud.dll" in group["paths"]]
        self.assertEqual(packs, ["plugins"])
        src = root / "plugin/buffhud/src"
        self.assertIn('.id = "buffhud"', (src / "plugin.cpp").read_text("utf-8"))
        self.assertIn('"OriginalFilename", "d2rl-buffhud.dll"', (src / "plugin.rc").read_text("utf-8"))
        for name in ("Buff-HUD", "PD2R", "PluginSDK", "toolkit"):
            self.assertEqual(data["project_files"][f"plugin/buffhud/licenses/{name}.txt"], f"licenses/pd2r-buffhud/{name}.txt")

    def test_plugins_install_in_the_mod_folder(self):  # #1180: file-name order puts core-rules before Cast Triggers
        self.assertIn(r'$plugins = Join-Path $Game "mods\$repoMod\d2rloader\plugins"', SCRIPT)

    def test_old_game_wide_copies_always_move(self):  # a second copy would load
        ours = re.search(r"^\$isOurs = \{(.*)\}", SCRIPT, re.M).group(1)
        for name in ('"core-*.dll"', '"cartographer.dll"', '"d2rl-charm-inv.*"'):
            self.assertIn(name, ours)
        self.assertIn("(& $isOurs $_.Name) -or -not $keepOthers", SCRIPT)
        self.assertIn("$keepOthers = $KeepExtras -or -not $slot", SCRIPT)  # #2523: a manual install keeps unrelated plugins

    def test_companions_reach_a_test_slot(self):  # through overlay()
        self.assertIn(r"generated\data would override", SCRIPT)
        self.assertIn("release.companions import overlay", SCRIPT)

    def test_cartographer_is_retired(self):  # #2367: no override, an old copy in the mod folder always moves out
        self.assertNotIn("[string]$Cartographer", SCRIPT)
        self.assertIn('$_.Name -eq "cartographer.dll"', SCRIPT)
        self.assertNotIn("if ($NoCartographer)", SCRIPT)


@unittest.skipUnless(shutil.which("powershell"), "install.ps1 needs Windows PowerShell")
class InstallHarness(unittest.TestCase):
    """#2617: a manual -Data install runs the base install once and puts both custom savepaths back, even when a later
    step fails. Scratch folders and a fake py only: no game, slot, save or cache is touched."""

    SAVES = {"modinfo.json": "Custom A/", f"{MOD}.mpq/modinfo.json": "Custom B/"}

    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.tmp, True)
        repo = self.tmp / "repo"
        (repo / "tools").mkdir(parents=True)
        shutil.copy(TOOLS / "install.ps1", repo / "tools" / "install.ps1")
        shutil.copy(TOOLS / "loot_filter_upgrade.ps1", repo / "tools")
        (repo / "tools" / "pd2_25d_install.py").write_text("", encoding="utf-8")
        (repo / "mod.json").write_text(json.dumps({"name": MOD}), encoding="utf-8")
        (repo / "companions").mkdir()
        shutil.copy(TOOLS.parent / "companions" / "manifest.json", repo / "companions" / "manifest.json")
        for source in json.loads((repo / "companions/manifest.json").read_text("utf-8"))["project_files"]:
            (repo / source).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy(TOOLS.parent / source, repo / source)
        layout = Path("files/data/global/ui/layouts/youdiedmodalhd.json")
        (repo / layout).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy(TOOLS.parent / layout, repo / layout)
        release = repo / "plugin" / "build" / "Release"
        release.mkdir(parents=True)
        for name in ("core-rules", "core-events", "core-ui", "aa-settings-host", "d2rl-buffhud"):
            (release / f"{name}.dll").write_bytes(b"x")
        self.game = self.tmp / "game"
        self.game.mkdir()
        (self.game / "D2R.exe").write_bytes(b"")
        for rel, save in self.SAVES.items():
            f = self.game / "mods" / MOD / rel
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_text(json.dumps({"name": MOD, "savepath": save}), encoding="utf-8")
        bin_ = self.tmp / "bin"
        bin_.mkdir()
        (bin_ / "fake_py.py").write_text(FAKE_PY, encoding="utf-8")
        (bin_ / "py.cmd").write_text(f'@"{sys.executable}" "{bin_ / "fake_py.py"}" %*\r\n', encoding="utf-8")
        self.repo, self.log = repo, self.tmp / "calls.log"
        self.env = dict(os.environ, PATH=f"{bin_}{os.pathsep}{os.environ['PATH']}", FAKE_LOG=str(self.log), FAKE_MOD=MOD,
                        FAKE_BACKUP=str(self.tmp / "backup"))
        # PSModulePath: a pwsh 7 parent leaves its own there, and Windows PowerShell then misses Get-FileHash (#3491)
        for k in ("MODKIT_TESTING_CONFIG", "MODKIT_RUN", "D2R_TOOLKIT", "PSMODULEPATH"):
            self.env.pop(k, None)

    def run_install(self, fail="", *extra):
        return subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(self.repo / "tools" / "install.ps1"),
                               "-Game", str(self.game), "-Data", str(self.repo), "-Toolkit", str(KIT), *extra],
                              env=dict(self.env, FAKE_FAIL=fail), capture_output=True, text=True)

    def calls(self):
        return self.log.read_text().splitlines() if self.log.exists() else []


@unittest.skipUnless(shutil.which("powershell"), "install.ps1 needs Windows PowerShell")
class ManualInstallSavepaths(InstallHarness):
    """#2617: see InstallHarness."""

    def install(self, fail=""):
        r = self.run_install(fail)
        self.assertEqual(self.log.read_text().count("base install"), 1, r.stdout + r.stderr)
        for rel, save in self.SAVES.items():
            info = json.loads((self.game / "mods" / MOD / rel).read_text(encoding="utf-8"))
            self.assertEqual(info["savepath"], save, rel)
        return r.returncode

    def test_old_filter_is_backed_up_and_migrated_once(self):
        mod = self.game / "mods" / MOD
        old = mod / "d2rloader/plugins/pyre-lootfilter.dll"
        target = old.with_name("loot-filter.dll")
        old.parent.mkdir(parents=True)
        old.write_bytes(b"previous")
        config = mod / "d2rloader/config"
        (config / "filter").mkdir(parents=True)
        old_config = config / "pyre-lootfilter.toml"
        settings = config / "loot-filter.toml"
        original = b'[pyre-lootfilter]\r\nenabled = false\r\nselected_filter = "filter/mine.json"\r\nunknown = 7 # keep\r\n'
        old_config.write_bytes(original)
        (config / "filter.json").write_bytes(b"legacy")
        (config / "filter/pd2r-starter.json").write_bytes(b"edited")
        shutil.copytree(TOOLS.parent / "companions/config", self.repo / "generated/companions/d2rloader/config")
        self.env["HUD_OVERLAY"] = "1"
        self.assertNotEqual(self.run_install("companions").returncode, 0)
        self.assertEqual(old.read_bytes(), b"previous")
        self.assertFalse(target.exists())
        self.assertFalse(settings.exists())
        result = self.run_install()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertFalse(old.exists())
        self.assertTrue(target.exists())
        self.assertTrue(any(p.read_bytes() == b"previous" for p in (self.tmp / "backup").rglob(old.name)))
        self.assertEqual(settings.read_bytes(), original.replace(b"[pyre-lootfilter]", b"[loot-filter]"))
        settings.write_bytes(b"[loot-filter]\nenabled = true\n")
        self.assertEqual(self.run_install().returncode, 0)
        self.assertEqual(settings.read_bytes(), b"[loot-filter]\nenabled = true\n")
        self.assertEqual((config / "filter.json").read_bytes(), b"legacy")
        self.assertEqual((config / "filter/pd2r-starter.json").read_bytes(), b"edited")

    def test_filter_upgrade_keeps_player_choices(self):
        self.env["HUD_OVERLAY"] = "1"
        mod = self.game / "mods" / MOD
        config = mod / "d2rloader/config"
        defaults = self.repo / "generated/companions/d2rloader/config"
        shutil.copytree(TOOLS.parent / "companions/config", defaults)
        (config / "filter").mkdir(parents=True)
        profile = {"name": "Mine", "version": 3, "rules": [
            {"show": {"ruleName": "Blue Zod glow", "conditions": {"code": ["r33"]},
                      "lightGlow": {"enabled": True, "color": "RGBA(35, 100, 255, 1)"}}},
            {"show": {"ruleName": "No Cham glow", "conditions": {"code": ["r32"]},
                      "lightBeam": {"color": "RGBA(255, 255, 255, 1)", "width": 63, "height": 610},
                      "lightGlow": {"enabled": False}}},
        ]}
        player = {config / "loot-filter.toml": (b'[loot-filter]\nenabled = false\nlight_beams = false\n'
                                               b'light_glows = true\nselected_filter = "filter/mine.json"\n'),
                  config / "filter/mine.json": json.dumps(profile).encode(), config / "other.ini": b"untouched"}
        for path, data in player.items():
            path.write_bytes(data)
        for fail in ("companions", ""):
            result = self.run_install(fail)
            self.assertEqual(result.returncode == 0, not fail, result.stderr)
            self.assertEqual({p: p.read_bytes() for p in player}, player)
            self.assertEqual(json.loads((config / "filter/mine.json").read_bytes()), profile)
            self.assertEqual(len(list((config / "filter").glob("pd2r-*.json"))), 7)
            dll = mod / "d2rloader/plugins/loot-filter.dll"
            if fail:
                self.assertFalse(dll.exists())
            else:
                self.assertEqual(dll.read_bytes(), (self.repo / "plugin/loot-filter/loot-filter.dll").read_bytes())

    def test_missing_or_corrupt_filter_stops_before_writes(self):
        dll = self.repo / "plugin/loot-filter/loot-filter.dll"
        dll.unlink()
        for data in (None, b"wrong"):
            if data:
                dll.write_bytes(data)
            result = self.run_install()
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("verified project loot filter", result.stderr)
            self.assertEqual(self.calls(), [])

    def test_conflicting_filter_stops_before_install(self):
        for base, name in ((self.game, "pyre-lootfilter.dll"), (self.game, "loot-filter.dll"),
                           (self.game / "mods" / MOD, "unhoarder.dll")):
            with self.subTest(base=base, name=name):
                other = base / "d2rloader/plugins" / name
                other.parent.mkdir(parents=True, exist_ok=True)
                other.write_bytes(b"standalone")
                config = base / "d2rloader/config/filter/mine.json"
                config.parent.mkdir(parents=True, exist_ok=True)
                config.write_bytes(b"custom")
                result = self.run_install("", "-KeepExtras")
                self.assertNotEqual(result.returncode, 0)
                self.assertIn("Cannot install loot-filter.dll", result.stderr)
                self.assertEqual(self.calls(), [])
                self.assertEqual(other.read_bytes(), b"standalone")
                self.assertEqual(config.read_bytes(), b"custom")
                other.unlink()

    def test_success(self):
        self.assertEqual(self.install(), 0)

    def test_companion_failure(self):
        self.assertNotEqual(self.install("companions"), 0)

    def test_map_link_failure(self):
        self.assertNotEqual(self.install("maps"), 0)

    def test_first_install_builds_the_maps_once(self):  # #3054: link_maps finds no tree, pd2_25d_install builds it
        self.assertEqual(self.install("nomaps"), 0)
        self.assertEqual([c for c in self.calls() if c.startswith("2.5D") and c != "2.5D --unlink"],
                         ["2.5D link_maps", "2.5D --link"])

    def test_validation_error_stops_the_install(self):  # #171: no install of data the validator rejects
        images = "hd/env/model/pd2r25d/m.model"
        old_dll = self.game / "mods" / MOD / "d2rloader" / "plugins" / "core-rules.dll"
        game_image = self.game / "mods" / MOD / f"{MOD}.mpq" / "data" / images
        project_image = self.repo / "files" / "data" / images
        for fail in ("validate", "crash"):
            with self.subTest(fail=fail):
                self.log.unlink(missing_ok=True)
                for f in (old_dll, game_image, project_image):  # an existing install and a stale project copy
                    f.parent.mkdir(parents=True, exist_ok=True)
                    f.write_bytes(b"old")
                r = self.run_install(fail)
                self.assertNotEqual(r.returncode, 0, r.stdout + r.stderr)
                self.assertIn("modkit build or validation failed", r.stdout + r.stderr)
                # validation runs before any write to the game: its DLLs and 2.5D images stay; files/data's copy goes
                self.assertEqual(self.calls(), ["2.5D --unlink", "modkit build"])
                self.assertEqual(old_dll.read_bytes(), b"old")
                self.assertEqual(game_image.read_bytes(), b"old")
                self.assertFalse(project_image.exists())

    def test_build_always_validates(self):  # #171: -NoValidate is a warned no-op, never --no-validate
        r = self.run_install("", "-NoValidate")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("-NoValidate is ignored", r.stdout + r.stderr)
        self.assertEqual([c for c in self.calls() if c.startswith("modkit")], ["modkit build"])
        self.assertNotEqual(self.run_install("validate", "-NoValidate").returncode, 0)


@unittest.skipUnless(shutil.which("powershell"), "install.ps1 needs Windows PowerShell")
class DeathRecapUpgrade(InstallHarness):
    def setUp(self):
        super().setUp()
        self.loader = self.game / "mods" / MOD / "d2rloader"
        self.old = self.loader / "plugins/death-recap.dll"
        self.new = self.loader / "plugins/zz-death-recap.dll"
        self.old.parent.mkdir(parents=True)
        self.settings = self.loader / "config/death-recap.toml"
        self.bindings = self.game / "d2rloader/config/input-bindings.toml"
        self.player = {self.settings: b"[death-recap]\nwindow_seconds = 17\nhistory_limit = 7\n",
                       self.bindings: b'[bindings."controller-qol-updates/aim-toggle"]\nprimary_key = 119\n'}
        for path, data in self.player.items():
            path.parent.mkdir(parents=True)
            path.write_bytes(data)
        self.env["HUD_OVERLAY"] = "1"
        cached = self.repo / "generated/companions/d2rloader/plugins" / self.new.name
        cached.parent.mkdir(parents=True)
        cached.write_bytes(b"published")

    def mode(self, slot):
        self.env["FAKE_SLOT"] = "3" if slot else ""
        self.env["MODKIT_RUN"] = "fixture"

    def check_player(self):
        for path, data in self.player.items():
            self.assertEqual(path.read_bytes(), data)

    def test_mismatched_pair_refused_before_writes(self):
        for rel in ("plugin/death-recap/death-recap.dll", "files/data/global/ui/layouts/youdiedmodalhd.json"):
            path = self.repo / rel
            original = path.read_bytes()
            path.write_bytes(b"stale")
            result = self.run_install("", "-KeepExtras")
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("matching HD layout", result.stderr)
            self.assertEqual(self.calls(), [])
            self.check_player()
            path.write_bytes(original)

    def test_global_copies_refused_before_writes(self):
        for slot in (False, True):
            self.mode(slot)
            for filename in ("death-recap.dll", "ZZ-Death-Recap.dll"):
                conflict = self.game / "d2rloader/plugins" / filename
                conflict.parent.mkdir(exist_ok=True)
                conflict.write_bytes(b"player")
                for flags in ((), ("-KeepExtras",)):
                    with self.subTest(slot=slot, filename=filename, flags=flags):
                        result = self.run_install("", *flags)
                        self.assertNotEqual(result.returncode, 0)
                        self.assertIn("game-wide plugins folder", result.stderr)
                        self.assertEqual(self.calls(), [])
                        self.assertFalse(self.new.exists())
                        self.assertEqual(conflict.read_bytes(), b"player")
                        self.check_player()
                conflict.unlink()

    def test_keep_extras_cannot_leave_mod_duplicate(self):
        self.old.write_bytes(b"standalone")
        self.new.write_bytes(b"prior")
        for slot in (False, True):
            self.mode(slot)
            result = self.run_install("", "-KeepExtras")
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("without -KeepExtras", result.stderr)
            self.assertEqual(self.calls(), [])
            self.assertEqual(self.old.read_bytes(), b"standalone")
            self.assertEqual(self.new.read_bytes(), b"prior")
            self.check_player()

    def upgrade(self, slot):
        self.mode(slot)
        self.old.write_bytes(b"standalone")
        self.new.write_bytes(b"older bundled DLL")
        result = self.run_install()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertFalse(self.old.exists())
        self.assertEqual((self.tmp / "backup/d2rloader/plugins/death-recap.dll").read_bytes(), b"standalone")
        self.assertEqual(self.new.read_bytes(), (self.repo / "plugin/death-recap/death-recap.dll").read_bytes())
        self.check_player()
        result = self.run_install("", "-KeepExtras")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(self.new.read_bytes(), (self.repo / "plugin/death-recap/death-recap.dll").read_bytes())
        self.check_player()

    def test_manual_upgrade(self):
        self.upgrade(False)

    def test_slot_upgrade(self):
        self.upgrade(True)


class DroppedCompanionCleanup(InstallHarness):
    """#1920, #2687, #2875: a full -Data install backs up, through the toolkit's move_retired, every unlisted DLL that is
    not ours with its config, and the dropped companions' configs; listed companions, first-party plugins and
    bindandsummon.toml stay. Not with -KeepExtras, not when the install fails, not from the toolkit's own install."""

    MOVED = ("plugins/Item Roll Ranges.dll", "plugins/d2rl-mercenary-drop-on-hire.dll", "plugins/BindAndSummon.dll",
             "plugins/someone-else.dll", "config/someone-else.toml", "config/mercenary-drop-on-hire.toml",
             "config/item-roll-ranges.toml", "config/celestialrayone.left-click-auras.toml")
    KEPT = ("plugins/d2rl-buffhud.dll", "plugins/core-rules.dll", "plugins/aa-settings-host.dll", "plugins/loot-filter.dll",
            "plugins/bind-and-summon.dll", "config/d2rloader.toml", "config/loot-filter.toml",
            "config/bindandsummon.toml")  # still read by the retained Bind And Summon

    def lay(self, base):
        for rel in self.MOVED + self.KEPT:
            f = base / "d2rloader" / rel
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_text(rel, encoding="utf-8")
        return base / "d2rloader"

    def assert_kept(self, loader, rels):
        for rel in rels:
            self.assertTrue((loader / rel).is_file(), rel)

    def test_default_install_backs_up_unlisted(self):  # review point 2
        loader = self.lay(self.game / "mods" / MOD)
        r = self.run_install()
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assert_kept(loader, self.KEPT)
        for rel in self.MOVED:
            self.assertFalse((loader / rel).exists(), rel)
            self.assertEqual((self.tmp / "backup" / "d2rloader" / rel).read_text(encoding="utf-8"), rel)

    def check_hud_install(self, previous=None, *extra):
        mod = self.game / "mods" / MOD
        dll = "d2rloader/plugins/d2rl-buffhud.dll"
        mpq = "d2rloader/plugins/d2rl-buffhud.mpq"
        if previous:
            for root in (self.game, mod):
                (root / dll).parent.mkdir(parents=True, exist_ok=True)
                (root / dll).write_bytes(b"old dll")
                (root / mpq).write_bytes(b"stock")
            (mod / "d2rloader/plugins/pd2r-buffhud.dll").write_bytes(b"prior candidate")
        record = mod / "d2rloader/companions-installed.json"
        if previous == "tracked":
            record.write_text(json.dumps([dll, mpq]), encoding="utf-8")
        # Run the pin's real overlay/prune on a fake download in the test repo.
        self.env["HUD_OVERLAY"] = "1"
        cached = self.repo / "generated/companions" / mpq
        cached.parent.mkdir(parents=True)
        cached.write_bytes(b"stock")
        result = self.run_install("", *extra)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(list(self.game.rglob("*buffhud.dll")), [mod / dll])
        self.assertEqual(list(self.game.rglob("*buffhud.mpq")), [mod / mpq])
        self.assertEqual((mod / dll).read_bytes(), b"x")
        self.assertEqual((mod / mpq).read_bytes(), b"stock")
        tracked = json.loads(record.read_text("utf-8"))
        self.assertNotIn(dll, tracked)
        self.assertIn(mpq, tracked)

    def test_hud_fresh_install(self):
        self.check_hud_install()

    def test_hud_tracked_upgrade(self):
        self.check_hud_install("tracked")

    def test_hud_untracked_upgrade_keep_extras(self):
        self.check_hud_install("untracked", "-KeepExtras")

    def test_keep_extras_moves_nothing(self):  # review point 1
        loader = self.lay(self.game / "mods" / MOD)
        r = self.run_install("", "-KeepExtras")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assert_kept(loader, self.MOVED + self.KEPT)

    def test_failed_map_link_moves_nothing(self):  # review point 4
        loader = self.lay(self.game / "mods" / MOD)
        self.assertNotEqual(self.run_install("maps").returncode, 0)
        self.assert_kept(loader, self.MOVED + self.KEPT)

    def test_toolkit_install_alone_moves_nothing(self):  # review point 3: companions.py install / overlay, no record
        sys.path.insert(0, str(KIT))
        from release.companions import overlay
        manifest = json.loads((self.repo / "companions" / "manifest.json").read_text(encoding="utf-8"))
        self.assertNotIn("retired", manifest)
        (self.repo / "companions" / "config").mkdir()
        for dst in (d for c in manifest["companions"] for d in c["files"].values() if not d.endswith("/")):
            f = self.repo / "generated" / "companions" / dst
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_text(dst, encoding="utf-8")
        loader = self.lay(self.game / "mods" / MOD)
        overlay(self.repo, self.game / "mods" / MOD, prune=True, backup=self.tmp / "backup")
        self.assert_kept(loader, self.MOVED + self.KEPT)


if __name__ == "__main__":
    unittest.main()
