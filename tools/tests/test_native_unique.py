"""plugin/core-events/maps/native_unique.h's ids (#2364): each `// <table> <name>` constant is that row of the port's
tables. A row id counts the data rows without the `Expansion` divider, as the game loads them."""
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


def ds1_spot(path, spot):
    """The tile of a DS1's special tile (wall orientation 10, style 30) of sequence `spot`."""
    data = path.read_bytes()
    _ver, w, h, _act, _tag, files = struct.unpack_from("<6i", data)
    pos = 24
    for _ in range(files):
        pos = data.index(b"\0", pos) + 1
    walls = struct.unpack_from("<i", data, pos)[0]
    pos += 8
    size = (w + 1) * (h + 1)
    found = []
    for wall in range(walls):
        tiles = struct.unpack_from(f"<{size}I", data, pos + wall * 2 * size * 4)
        kinds = struct.unpack_from(f"<{size}I", data, pos + (wall * 2 + 1) * size * 4)
        found += [(i % (w + 1), i // (w + 1)) for i in range(size)
                  if kinds[i] & 0xff == 10 and tiles[i] >> 20 & 0x3f == 30 and tiles[i] >> 8 & 0x3f == spot]
    assert len(found) == 1, found
    return found[0]


class ZharPlaceholders(unittest.TestCase):
    def test_hub_portals_are_next_to_the_spot_their_trips_start_from(self):
        # RoomAtXY sees only the rooms around its start (#3572): from the hub's spot 11 it reaches all three portals,
        # from its arrival beside Zhar (spot 0) none. A preset's rooms are 8x8 tiles of 5 subtiles.
        hub = ROOT / "files/data/global/tiles/pd2r25d/zharlibrary.ds1"
        portals = re.findall(r"\{Hub, PlaceholderA(?: \+ \d)?, (\d+), (\d+)\}", ZHAR)
        self.assertEqual(len(portals), 3)

        def near(spot, portal):
            return all(abs(t // 8 - int(p) // 40) <= 1 for t, p in zip(ds1_spot(hub, spot), portal))

        self.assertEqual([near(11, p) for p in portals], [True] * 3)
        self.assertEqual([near(0, p) for p in portals], [False] * 3)
        self.assertIn("Warp(game, player, FieldValue(game, link, 1), WingSpot, ", ZHAR)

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
        self.assertNotIn(b"portal", (folder / "zharportal_closed.json").read_bytes().lower())
        self.assertIn("Spawn(game, room, Closed, x, y, ModeClosed, Hub)", ZHAR)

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
