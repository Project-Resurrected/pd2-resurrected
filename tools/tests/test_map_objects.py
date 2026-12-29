"""The packaged DS1s change only PD2's missing interactable ids (#3770)."""
import csv
import shutil
import struct
import sys
import tempfile
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import map_objects as maps  # noqa: E402

DATA = ROOT / "files/data"
TILES = Path("global/tiles/pd2r25d")
EXCEL = Path("global/excel")


class MapObjects(unittest.TestCase):
    def test_packaged_placements(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            (out / EXCEL).mkdir(parents=True)
            for table in ("objects.txt", "objpreset.txt"):
                shutil.copy(DATA / EXCEL / table, out / EXCEL)
            shutil.copytree(DATA / TILES, out / TILES)
            self.assertEqual(maps.build(out), 366)
            self.assertEqual(maps.build(out), 0)
            self.check_layouts(out)

    def check_layouts(self, out):
        presets, added = {}, set()
        with (DATA / EXCEL / "objpreset.txt").open() as f:
            for row in csv.DictReader(f, delimiter="\t"):
                key = int(row["Act"]) - 1, int(row["Index"])
                self.assertNotIn(key, presets)
                presets[key] = row["ObjectClass"].lower()
                if row["*Notes"] == "PD2R":
                    added.add(key)
        stock = {(a, i) for a, count in enumerate(maps.STOCK) for i in range(count)}
        self.assertEqual(presets.keys() - added, stock)
        used = set()
        counts = {}
        for path in (DATA / TILES).glob("*.ds1"):
            original = path.read_bytes()
            built = bytearray((out / TILES / path.name).read_bytes())
            act, offsets = maps.object_offsets(original)
            changed = Counter()
            for pos in offsets:
                kind, old = struct.unpack_from("<2i", original, pos)
                if kind == 2 and old >= 0:
                    self.assertNotIn((act, old), added, path.name)
                new, = struct.unpack_from("<i", built, pos + 4)
                if old == new:
                    continue
                self.assertEqual(kind, 2)
                self.assertLess(old, 0)
                source = divmod(act * 150 + old, 150)
                self.assertIn(source, stock)
                self.assertEqual(presets[act, new], presets[source], path.name)
                used.add((act, new))
                changed[presets[source]] += 1
                struct.pack_into("<i", built, pos + 4, old)
            self.assertTrue(built == original, path.name)  # including x/y, flags, layers and paths
            if changed:
                counts[path.stem] = changed
        self.assertEqual(added, used & added)
        self.assertEqual(len(counts), 31)
        self.assertEqual(counts["urehcity"], {"tombchest1": 11, "tombchest2": 9})
        self.assertEqual([sum(n for c, n in counts[f"kyovoshad{i}"].items()
                              if c.startswith(("weaponrack", "armorstand"))) for i in (1, 2)], [14, 17])
        self.assertEqual(counts["djinnsdomain"]["desertirongratedoorright"], 2)
        self.assertEqual(counts["djinnsdomain"]["tombact2"], 2)
        self.assertEqual(counts["realmoftorment1"], {"act1cathedralshrine": 2})
        for name in ("lucionvault", "voideventmap", "zharlibrary", "darktemple", "fortress1"):
            self.assertNotIn(name, counts)
        self.assertNotIn("waypointdesertvalley", counts["djinnsdomain"])

    def test_install_and_release_translate_after_build(self):
        for path in ("tools/install.ps1", ".github/workflows/release.yml"):
            script = (ROOT / path).read_text("utf-8")
            self.assertLess(script.index("-m modkit build"), script.index("map_objects.py"))
            self.assertLess(script.index("map_objects.py"), script.index("native_lava_maps.py"))
