"""Only translated type-2 IDs (negative ones and the vault's 773) change in the packaged native maps."""
import csv
import shutil
import struct
import sys
import tempfile
import unittest
from collections import Counter
from pathlib import Path

from data_tables import committed_csv_rows

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import map_objects as maps  # noqa: E402

DATA = ROOT / "files/data"
TILES = Path("global/tiles/pd2r25d")
EXCEL = Path("global/excel")
# What #4038 left out (#4054)
LEFT_OUT = {"waypointact2": 3, "waypointdesertvalley": 3, "skeletonspawnhell": 181, "skeletonspawnhell2": 52,
            "placearcanethingamajig": 74}


class MapObjects(unittest.TestCase):
    def test_packaged_placements(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            (out / EXCEL).mkdir(parents=True)
            shutil.copy(DATA / EXCEL / "objpreset.txt", out / EXCEL)
            shutil.copytree(DATA / TILES, out / TILES)
            self.assertEqual(maps.build(out), 10659)
            self.assertEqual(maps.build(out), 0)
            self.check_layouts(out)

    def test_bitter_depths_vault_chests(self):
        # #4191: the map places its LucionChests as id 773, object class 773 - 150 in 1.13c
        with (DATA / EXCEL / "objects.txt").open(encoding="latin-1") as f:
            rows = csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE)
            self.assertEqual([r["*ID"] for r in rows if r["Class"] == "LucionChest"], [str(773 - 150)])
        source = (DATA / TILES / "bitterdepths.ds1").read_bytes()
        act, offsets = maps.object_offsets(source)
        places = [pos for pos in offsets if struct.unpack_from("<2i", source, pos) == (2, 773)]
        self.assertEqual((act, len(places)), (1, 20))
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            (out / EXCEL).mkdir(parents=True)
            (out / TILES).mkdir(parents=True)
            shutil.copy(DATA / EXCEL / "objpreset.txt", out / EXCEL)
            shutil.copy(DATA / TILES / "bitterdepths.ds1", out / TILES)
            self.assertEqual(maps.build(out), 20)
            self.assertEqual(maps.build(out), 0)
            built = (out / TILES / "bitterdepths.ds1").read_bytes()
        _, local = maps.presets(DATA / EXCEL)
        expected = bytearray(source)
        for pos in places:  # only the id changes: the 20 places keep their x, y and flags
            struct.pack_into("<i", expected, pos + 4, local[act, "lucionchest"])
        self.assertEqual(built, bytes(expected))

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
        with (DATA / EXCEL / "objects.txt").open(encoding="latin-1") as f:
            objects = {r["Class"].lower(): r for r in csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE)}
        used = set()
        counts = {}
        markers = {(0, 137): "blocker_teleport_xy", (0, 138): "blocker_teleport_x", (0, 139): "blocker_teleport_y"}
        for path in (DATA / TILES).glob("*.ds1"):
            original = path.read_bytes()
            built = bytearray((out / TILES / path.name).read_bytes())
            act, offsets = maps.object_offsets(original)
            changed = Counter()
            native, translated = set(), set()
            for pos in offsets:
                kind, old, x, y = struct.unpack_from("<4i", original, pos)
                if kind == 2 and old >= 0:
                    self.assertNotIn((act, old), added, path.name)
                    native.add((presets.get((act, old)), x, y))
                new, = struct.unpack_from("<i", built, pos + 4)
                if old == new:
                    continue
                self.assertEqual(kind, 2)
                name = presets[act, new]
                if old < 0:
                    source = divmod(act * 150 + old, 150)
                    self.assertTrue(source in stock or source in markers)
                    self.assertEqual(name, markers.get(source, presets.get(source)), path.name)
                else:
                    self.assertEqual((path.stem, act, old, name), ("bitterdepths", 1, 773, "lucionchest"))
                self.assertIn(name, objects)
                translated.add((name, x, y))
                used.add((act, new))
                changed[name] += 1
                struct.pack_into("<i", built, pos + 4, old)
            self.assertTrue(built == original, path.name)  # including x/y, flags, layers and paths
            self.assertFalse(native & translated, path.name)
            if changed:
                counts[path.stem] = changed
        self.assertEqual(added, used & added)
        self.assertEqual(len(counts), 62)
        totals = sum(counts.values(), Counter())
        self.assertEqual(sum(n for k, n in totals.items() if objects[k]["Selectable0"] == "1"), 392)
        self.assertEqual(sum(totals[k] for k in markers.values()), 158)
        self.assertEqual((totals["fog"], totals["flies"]), (3155, 1677))
        self.assertEqual((counts["urehcity"]["tombchest1"], counts["urehcity"]["tombchest2"]), (11, 9))
        self.assertEqual([sum(n for c, n in counts[f"kyovoshad{i}"].items()
                              if c.startswith(("weaponrack", "armorstand"))) for i in (1, 2)], [14, 17])
        self.assertEqual(counts["djinnsdomain"]["desertirongratedoorright"], 2)
        self.assertEqual(counts["djinnsdomain"]["tombact2"], 2)
        self.assertEqual(counts["realmoftorment1"]["act1cathedralshrine"], 2)
        self.assertEqual(counts["bitterdepths"], {"lucionchest": 20})
        self.assertNotIn("consolationchest", counts["lucionvault"])
        self.assertNotIn("voideventmap", counts)
        self.assertFalse({"controlobject", "goldproxy"} & totals.keys())
        self.assertEqual({name: totals[name] for name in LEFT_OUT}, LEFT_OUT)
        self.check_arrivals(out, presets, objects)

    def check_arrivals(self, out, presets, objects):
        """A level with Position 0 puts arriving players at its waypoint: no layout may lose it (#4054)."""
        def waypoints(path, flat):
            act, units = maps.ds1_objects(path)
            keys = (divmod(act * 150 + i, 150) if flat else (act, i) for kind, i in units if kind == 2)
            return sum(objects.get(presets.get(key), {}).get("OperateFn") == "23" for key in keys)

        by_entry = {row["Id"]: row for row in committed_csv_rows("levels", quoting=csv.QUOTE_NONE) if row["Position"] == "0"}
        checked = {}
        for row in committed_csv_rows("lvlprest", quoting=csv.QUOTE_NONE):
            for i in range(1, 7):
                name = Path((row[f"File{i}"] or "").replace("\\", "/")).name
                if row["LevelId"] in by_entry and (DATA / TILES / name).suffix == ".ds1":
                    checked[name.lower()] = waypoints(out / TILES / name, False)
                    self.assertEqual(checked[name.lower()], waypoints(DATA / TILES / name, True), name)
        self.assertEqual(checked["djinnsdomain.ds1"], 1)  # was 0: players arrived at the stairs to the red half

    def test_install_and_release_translate_after_build(self):
        for path in ("tools/install.ps1", ".github/workflows/release.yml"):
            script = (ROOT / path).read_text("utf-8")
            self.assertLess(script.index("-m modkit build"), script.index("map_objects.py"))
            self.assertLess(script.index("map_objects.py"), script.index("native_lava_maps.py"))
