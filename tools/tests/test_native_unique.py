"""plugin/core-events/maps/native_unique.h's ids (#2364): each `// <table> <name>` constant is that row of the port's
tables. A row id counts the data rows without the `Expansion` divider, as the game loads them."""
import json
import re
import struct
import unittest
from pathlib import Path

import data_tables

ROOT = Path(__file__).resolve().parents[2]
HEADER = (ROOT / "plugin/core-events/maps/native_unique.h").read_text("utf-8")
ZHAR = (ROOT / "plugin/core-events/maps/native_zhar.cpp").read_text("utf-8")
ZHAR_DS1 = {"Hub": "zharlibrary", "FirstWing": "zharrivers", "FirstWing + 1": "zharice", "FirstWing + 2": "zharkurast"}
UNIQUE = (ROOT / "plugin/core-events/maps/native_unique.cpp").read_text("utf-8")
NAME_COLUMN = {"monstats": "Id", "objects": "Name", "levels": "Name", "sounds": "Sound"}


def ids(table):
    if table == "levels":
        return {int(r["Id"]): r["Name"] for r in data_tables.rows("levels") if r.get("Id", "").isdigit()}
    # the divider row names itself in its first column (`Class` in objects)
    rows = [r[NAME_COLUMN[table]] for r in data_tables.rows(table) if next(iter(r.values())) != "Expansion"]
    return dict(enumerate(rows))


def ds1_objects(path):
    """A DS1's (type, id, x, y) objects (version 18, as the pd2r25d ones are)."""
    data = path.read_bytes()
    ver, w, h, _act, tag, files = struct.unpack_from("<6i", data)
    assert ver == 18, ver
    pos = 24
    for _ in range(files):
        pos = data.index(b"\0", pos) + 1
    walls, floors = struct.unpack_from("<2i", data, pos)
    pos += 8 + (walls * 2 + floors + 1 + (tag in (1, 2))) * (w + 1) * (h + 1) * 4
    count = struct.unpack_from("<i", data, pos)[0]
    return [struct.unpack_from("<4i", data, pos + 4 + i * 20) for i in range(count)]


class ZharPlaceholders(unittest.TestCase):
    def test_a_trip_loads_the_room_at_its_end(self):
        # #3572: RoomAtXY sees only loaded rooms around its start; the hub's portals are far from its arrival, and a town
        # portal cast beside one lets D2R unload its room. Found before the warp, so a failed trip leaves the player be.
        body = re.search(r"^auto Warp\(.*?^}", ZHAR, re.M | re.S).group(0)
        self.assertNotIn("RoomAtXY", body)
        first, second = [m.start() for m in re.finditer(r"LevelRoomAt\(game, nullptr, level, x, y\)", body)]
        self.assertTrue(first < body.index("WarpToLevel") < second < body.index("TeleportUnit"))

    def test_spots_are_the_ds1s_placeholders(self):
        # native_zhar.cpp's Placeholders (#2431): each is a negative-id object of its level's DS1, A-C consecutive ids
        spots = re.findall(r"\{(Hub|FirstWing(?: \+ \d)?), Placeholder(A|B)(?: \+ (\d))?, (\d+), (\d+)\}", ZHAR)
        self.assertEqual(len(spots), 9)
        first = {}
        for level, letter, plus, x, y in spots:
            with self.subTest(level=level, x=x, y=y):
                objects = ds1_objects(ROOT / f"files/data/global/tiles/pd2r25d/{ZHAR_DS1[level]}.ds1")
                ids = [i for t, i, ox, oy in objects if t == 2 and i < 0 and (ox, oy) == (int(x), int(y))]
                self.assertEqual(len(ids), 1)
                k = (letter == "B") + int(plus or 0)
                first.setdefault(level, ids[0] - k)
                self.assertEqual(ids[0], first[level] + k)


class PortedSounds(unittest.TestCase):
    def test_rows_find_their_files(self):
        # #3574: IsLocal 1 looks in the voice folder, so the line is silent
        sfx = ROOT / "files/data/hd/global/sfx"
        names = {line.split("\t")[0] for line in (ROOT / "merge/sounds.tsv").read_text("utf-8").splitlines()
                 if line and not line.startswith("#")}
        rows = [r for r in data_tables.rows("sounds") if r["Sound"] in names]
        self.assertEqual(len(rows), len(names))
        for r in rows:
            with self.subTest(r["Sound"]):
                self.assertEqual(r["IsLocal"], "0")
                self.assertTrue((sfx / r["FileName"].replace("\\", "/").lower()).is_file())


class ZharPortals(unittest.TestCase):
    def test_objects_have_the_modes_they_are_placed_in(self):
        # the game asserts (Gfx.cpp:1554) on an object in a mode its row does not set (#3569)
        rows = {r["Class"]: r for r in data_tables.rows("objects")}
        for name in ("zharportal_blue", "zharportal_red", "zharportal_travel", "zharportal_closed"):
            for mode in range(3):
                with self.subTest(name=name, mode=mode):
                    self.assertEqual(rows[name][f"Mode{mode}"], "1")

    def test_own_rows_keep_the_blue_portals_legacy_look(self):
        # #3573, #3575: only the HD definition, found by Class, differs from zharportal_blue
        for table, own in (("objects", ("Class", "*ID")), ("objtype", ("Name",))):
            rows = {next(iter(r.values())): r for r in data_tables.rows(table)}
            blue = {k: v for k, v in rows["zharportal_blue"].items() if k not in own}
            for name in ("zharportal_travel", "zharportal_closed"):
                with self.subTest(table=table, name=name):
                    self.assertEqual({k: v for k, v in rows[name].items() if k not in own}, blue)

    def test_hd_looks(self):
        folder = ROOT / "files/data/hd/objects/vfx_only"
        self.assertEqual((folder / "zharportal_travel.json").read_bytes(), (folder / "zharportal_red.json").read_bytes())
        closed = json.loads((folder.parent / "env_manmade/zharportal_closed.json").read_bytes())
        self.assertEqual([p["path"].rsplit("/", 1)[1] for p in closed["dependencies"]["particles"]],
                         ["vfx_diabloe_seal_1.particles"])
        self.assertIn("Spawn(game, room, Closed, x, y, ModeClosed, Hub)", ZHAR)
        tome = re.search(r"^auto ReadTome\(.*?^}", ZHAR, re.M | re.S).group(0)
        self.assertIn("row = blue ? BluePortal : ZharRed;", tome)
        self.assertLess(tome.index("Spawn(game, room, row, x, y, ModeOpening, Hub)"), tome.index("sig::RemoveUnit"))

    def test_no_file_constant_is_hidden_by_the_header(self):
        # inside `namespace native_unique` the header's constant wins over the file's own one of the same name (#3569)
        shared = set(re.findall(r"^inline constexpr \w+ (\w+)", HEADER, re.M))
        self.assertIn("RedPortal", shared)
        for name, source in (("native_zhar.cpp", ZHAR), ("native_unique.cpp", UNIQUE)):
            with self.subTest(name):
                lines = re.findall(r"^constexpr [^;]*;", source, re.M)
                own = {n for line in lines for n in re.findall(r"(\w+)(?:\[\w*\])* = ", line)}
                self.assertEqual(own & shared, set())


class VoidPlaceholders(unittest.TestCase):
    def test_spots_are_the_ds1s_placeholders(self):
        # native_unique.cpp's VoidPlaceholders (#2477): A-C are voideventmap.ds1's objects -310, -309, -308
        body = re.search(r"VoidPlaceholders\[\]\[2\] = \{(.*?)\};", UNIQUE).group(1)
        spots = [(int(x), int(y)) for x, y in re.findall(r"\{(\d+), (\d+)\}", body)]
        objects = ds1_objects(ROOT / "files/data/global/tiles/pd2r25d/voideventmap.ds1")
        placeholders = [(x, y) for i in (-310, -309, -308) for t, oid, x, y in objects if t == 2 and oid == i]
        self.assertEqual(spots, placeholders)

    def test_decor_is_the_ds1s_other_negative_ids(self):
        # native_unique.cpp's VoidDecor (#2479): act IV DS1, so id -> preset slot 450 + id -> objects row
        rows = {-436: 70, -130: 214, -129: 215, -64: 212}
        body = re.search(r"VoidDecor\[\]\[3\] = \{(.*?)\};", UNIQUE, re.S).group(1)
        decor = sorted(tuple(map(int, t)) for t in re.findall(r"\{(\d+), (\d+), (\d+)\}", body))
        objects = ds1_objects(ROOT / "files/data/global/tiles/pd2r25d/voideventmap.ds1")
        negative = {oid for t, oid, _x, _y in objects if t == 2 and oid < 0}
        self.assertEqual(negative - set(rows), {-310, -309, -308})  # no negative id left unplaced
        self.assertEqual(decor, sorted((rows[oid], x, y) for t, oid, x, y in objects if t == 2 and oid in rows))
        kinds = re.search(r"VoidDecorRows\[\] = \{(.*?)\};", UNIQUE).group(1)
        self.assertEqual(sorted(map(int, kinds.split(","))), sorted(rows.values()))


class NativeUniqueIds(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)

    def test_every_named_constant_is_its_row(self):
        found = re.findall(r"constexpr int32_t (\w+) = (\d+);\s*// (monstats|objects|levels|sounds) ([^;(\n]+?)(?: \(|;|$)",
                           HEADER, re.M)
        self.assertGreaterEqual(len(found), 25)
        tables = {t: ids(t) for t in NAME_COLUMN}
        for const, row, table, name in found:
            with self.subTest(const):
                self.assertEqual(tables[table].get(int(row)), name.strip())

    def test_followers(self):
        mon, obj = ids("monstats"), ids("objects")
        self.assertEqual([mon[755 + i] for i in range(3)], ["lesserhydra1", "lesserhydra2", "lesserhydra3"])
        self.assertEqual([obj[604 + i] for i in range(3)],
                         ["preset_placeholder_A", "preset_placeholder_B", "preset_placeholder_C"])


if __name__ == "__main__":
    unittest.main()
