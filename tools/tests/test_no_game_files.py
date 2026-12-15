"""No game install, CASC, save or dump files in git (ADR 0007): the only committed game data is the built files/data/."""
import hashlib
import re
import tempfile
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DIRS = ("pd2-data/", "generated/", "d2r-data/", "dist/", "coverage/", "out/", "import/")
EXT = {".mpq", ".casc", ".idx", ".exe", ".dll", ".pdb", ".dmp", ".mdmp", ".d2s", ".d2i", ".ctlo", ".key",
       ".ma0", ".ma1", ".ma2", ".ma3"}
CASC = re.compile(r"(^|/)(data\.\d{3}|\.build\.info|shmem)$", re.I)
TOP = {".claude", ".github", ".gitignore", ".gitattributes", "AGENTS.md", "CHANGELOG.md", "GLOSSARY.md",
       "README.md", "CONTRIBUTING.md", "SECURITY.md", "changelog.d", "companions", "docs", "files", "merge", "mod.json", "pd2-baseline.json",
       "pd2-import.txt", "plugin", "release.toml", "tests", "toolkit.version", "tools", "check_public.allow", "ruff.toml", ".d2r-project.toml",
       "LICENSE", "NOTICE.md", "art"}


# This project plugin is distributed in binary form. No other path or build is approved.
FILTER = "plugin/loot-filter/loot-filter.dll"
FILTER_SHA256 = "6ea161095b355b7304b2c0432a487e2526d59ef33a70161f2574e3a411ca7d66"


def reviewed_filter(root: Path, path: str) -> bool:
    dll = root / path
    return (path == FILTER and not dll.is_symlink() and dll.is_file()
            and hashlib.sha256(dll.read_bytes()).hexdigest() == FILTER_SHA256)


def offenders(paths: list[str], root: Path = ROOT) -> list[str]:
    return [p for p in paths if p.startswith(DIRS) or CASC.search(p)
            or (Path(p).suffix.lower() in EXT and not reviewed_filter(root, p))
            or (p.split("/")[0] not in TOP and not re.fullmatch(r"release/notes/[^/]+\.md", p))
            or (p.startswith("files/") and not p.startswith("files/data/"))]


class NoGameFiles(unittest.TestCase):
    def test_rules(self):
        bad = ["pd2-data/x.txt", "generated/data/a.txt", "a/b.d2s", "x/data.012", "x/.build.info", "out/data/a.txt",
               "import/a.txt", "dumps/D2R.DMP", "plugin/core.dll", "newtop/a.txt", "files/other/a.txt", "patches/010-a.json",
               "release/notes/game.dll", "release/other.md", "release/notes/nested/file.md"]
        good = ["files/data/global/excel/skills.txt", "files/data/hd/x.sprite", "merge/art/items/a.png", "tools/x.py",
                "release/notes/0.2.5-alpha.md"]
        self.assertEqual(offenders(bad + good), bad)

    def test_only_reviewed_filter_at_its_exact_path(self):
        self.assertEqual(offenders([FILTER]), [])
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            dll = root / FILTER
            dll.parent.mkdir(parents=True)
            self.assertEqual(offenders([FILTER], root), [FILTER])
            data = (ROOT / FILTER).read_bytes()
            dll.write_bytes(data + b"x")
            other = "plugin/loot-filter/other.dll"
            (root / other).write_bytes(data)
            self.assertEqual(offenders([FILTER, other], root), [FILTER, other])

    def test_tracked_tree(self):
        try:
            files = subprocess.run(["git", "-C", str(ROOT), "ls-files"], capture_output=True, text=True,
                                   check=True).stdout.splitlines()
        except (OSError, subprocess.CalledProcessError):
            self.skipTest("not a git checkout")
        self.assertEqual(offenders(files), [], "game install, save, dump or unlisted files are tracked (ADR 0007)")


if __name__ == "__main__":
    unittest.main()
