"""install.ps1 finds slots and backups through the toolkit's testing/install_target.py (#2523). Synthetic temp dirs only.

The gate itself (refusals, junctions, backup folder) is tested in the toolkit's tests/test_install_target.py."""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))
from pd2_table import toolkit  # noqa: E402

KIT = str(toolkit(TOOLS.parent))


class Slots(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.source = self.game(self.tmp / "source")
        self.slot2 = self.game(self.tmp / "anywhere" / "two")
        self.config = self.tmp / "cfg" / "testing.toml"
        self.write_config()

    def game(self, d):
        d.mkdir(parents=True)
        (d / "D2R.exe").write_bytes(b"")
        return d

    def write_config(self, extra=""):
        self.config.parent.mkdir(exist_ok=True)
        self.config.write_text(
            f'[game]\ninstall_dir = "{self.source.as_posix()}"\nslots_dir = "{(self.tmp / "slots").as_posix()}"\n'
            f'slot_dirs = {{ "2" = "{self.slot2.as_posix()}" }}\nslot_count = 3\n'
            f'[mod]\nfolder = "PD2Resurrected"\n[saves]\nroot = "{(self.tmp / "saves").as_posix()}"\n{extra}'
            f'[runs]\ndir = "{(self.tmp / "runs").as_posix()}"\n', encoding="utf-8")

    def lock(self, n, owner):
        d = self.tmp / "runs" / f"game.lock.{n}"
        d.mkdir(parents=True)
        (d / "owner.txt").write_text(owner, encoding="utf-8")


@unittest.skipUnless(shutil.which("powershell"), "install.ps1 needs Windows PowerShell")
class DryRun(Slots):
    """install.ps1 -DryRun lists what it would copy and move and leaves every file where it was."""

    def run_install(self, game, run=None, own_console=False):
        env = dict(os.environ, MODKIT_TESTING_CONFIG=str(self.config), MODKIT_RUN=run or "")
        if own_console:
            env.pop("PYTHONIOENCODING", None)
            env.pop("PYTHONUTF8", None)
        env.pop("PSMODULEPATH", None)   # a pwsh 7 parent's module path hides Get-FileHash from Windows PowerShell (#3491)
        return subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(TOOLS / "install.ps1"),
                               "-Game", str(game), "-Toolkit", KIT, "-DryRun"], env=env, capture_output=True, text=True,
                              encoding="oem" if own_console else None,
                              creationflags=subprocess.CREATE_NO_WINDOW if own_console else 0)

    def strays(self, game):
        g = game / "d2rloader" / "plugins"
        g.mkdir(parents=True)
        for n in ("core-rules.dll", "pyre-stashsearch.dll", "third-party.dll", "test-harness.dll"):
            (g / n).write_bytes(b"x")
        return sorted(p.name for p in g.iterdir())

    def test_manual_install_keeps_unrelated_plugins(self):
        dev = self.game(self.tmp / "dev")
        before = self.strays(dev)
        r = self.run_install(dev)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("manual development install", r.stdout)
        self.assertIn("core-rules.dll ->", r.stdout.split("would move", 1)[1])
        self.assertIn("pyre-stashsearch.dll ->", r.stdout)  # a pre-#1180 game-wide companion would load twice
        self.assertNotIn("third-party.dll ->", r.stdout)
        self.assertIn("dry run: nothing written", r.stdout)
        self.assertEqual(sorted(p.name for p in (dev / "d2rloader" / "plugins").iterdir()), before)
        self.assertFalse((dev / "mods").exists())

    def test_slot_moves_strays_and_writes_nothing(self):
        before = self.strays(self.slot2)
        self.lock(2, "lane")
        r = self.run_install(self.slot2, run="lane")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("third-party.dll ->", r.stdout)
        self.assertNotIn("test-harness.dll ->", r.stdout)
        self.assertEqual(sorted(p.name for p in (self.slot2 / "d2rloader" / "plugins").iterdir()), before)
        self.assertFalse((self.config.parent / "backups").exists())

    def test_backup_keeps_the_letters_of_the_folder(self):  # #3862
        # A console of its own has Windows' code page, as a player's window does; Python is left at its default encoding
        for name in ("Jeux \u00e9", "\u0418\u0433\u0440\u044b"):
            with self.subTest(ascii(name)):
                dev = self.game(self.tmp / name)
                self.strays(dev)
                r = self.run_install(dev, own_console=True)
                self.assertEqual(r.returncode, 0, ascii(r.stdout + r.stderr))
                shown = name.encode("oem", "replace").decode("oem")
                self.assertRegex(r.stdout, rf"core-rules\.dll -> .*\\{re.escape(shown)}\r?\n")

    def test_unlocked_slot_refused(self):
        r = self.run_install(self.slot2, run="lane")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("nothing written", r.stdout + r.stderr)
        self.assertFalse((self.slot2 / "mods").exists())

    def test_only_a_game_in_this_folder_must_be_closed(self):  # #3863
        dev = self.game(self.tmp / "D2R")
        env = dict(os.environ, MODKIT_TESTING_CONFIG=str(self.config), MODKIT_RUN="")
        env.pop("PSMODULEPATH", None)
        for running, code in (("D2R 2", 0), ("D2R", 1)):
            with self.subTest(running):
                exe = self.tmp / running / "D2R.exe"
                script = (f"function Get-Process {{ [pscustomobject]@{{ Path = '{exe}' }} }}; "
                          f"& '{TOOLS / 'install.ps1'}' -Game '{dev}' -Toolkit '{KIT}' -DryRun")
                r = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", script], env=env,
                                   capture_output=True, text=True)
                self.assertEqual(r.returncode, code, r.stdout + r.stderr)
                self.assertEqual("closeitfirst" in "".join(r.stderr.split()), code == 1, r.stderr)   # it wraps


if __name__ == "__main__":
    unittest.main()
