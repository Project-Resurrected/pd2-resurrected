"""Map event progress (#4129): it divides by PD2's room count of the level (0x1038b1d0), which a full clear reaches."""
import re
import unittest

import data_tables

PLUGIN = data_tables.ROOT / "plugin"
TIERS = {"t1m", "t2m", "t3m"}  # dungeons and unique maps roll no event
DEFAULT = 200


def source(name):
    return (PLUGIN / name).read_text(encoding="utf-8")


def pd2_rooms():
    """{native level id: (PD2's room count, PD2's level name)} of event_roll.h."""
    rows = re.findall(r"^\t\{(\d+), (\d+)\},  // \d+ (.+?)\r?$", source("common/event_roll.h"), re.M)
    return {int(level): (int(rooms), name) for level, rooms, name in rows}


def layouts():
    """{native level id: [(all rooms, rooms a full clear makes)] per DS1}: the walkable rooms and the 8 around each."""
    text = source("common/native_map_rooms.h")
    bits = {name: [int(word, 16) for word in re.findall(r"0x[0-9a-f]+", words)]
            for name, words in re.findall(r"(Rooms\d+_\d+)\[\] = \{([^}]*)\}", text)}
    out = {}
    for level, columns, rows, name in re.findall(r"\{(\d+), \d+, \d+, (\d+), (\d+), \d+, (Rooms\d+_\d+)\}", text):
        w, h = int(columns), int(rows)
        walk = [(i % w, i // w) for i in range(w * h) if bits[name][i // 64] >> i % 64 & 1]
        made = {(c + x, r + y) for c, r in walk for x in (-1, 0, 1) for y in (-1, 0, 1)
                if 0 <= c + x < w and 0 <= r + y < h}
        out.setdefault(int(level), []).append((w * h, len(made)))
    return out


class MapEventRooms(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)

    def test_level_ids(self):
        ids = {}
        for line in (data_tables.ROOT / "merge/ids-levels.tsv").read_text(encoding="utf-8").splitlines():
            if line and not line.startswith("#"):
                name, level = line.split("\t")[:2]
                ids[name] = level
        rooms = pd2_rooms()
        self.assertEqual(len(rooms), 26)
        for level, (_, name) in rooms.items():
            self.assertEqual(ids[name], str(level), name)

    def test_a_full_clear_reaches_the_events(self):
        rooms, made = pd2_rooms(), layouts()
        levels = [int(r["len"]) for r in data_tables.rows("misc") if r["type"] in TIERS and r["spawnable"] == "1"]
        self.assertEqual(len(levels), 29)
        for level in levels:
            full = rooms.get(level, (DEFAULT, ""))[0]
            for total, cleared in made[level]:
                with self.subTest(level=level, rooms=total):
                    # one event spawns when rand() % 100 + progress > 140: never below 42
                    self.assertGreater(cleared * 100 // full, 80)

    def test_the_progress_uses_it(self):
        self.assertTrue("event_roll::RoomsOf(level)" in source("core-events/map_events.cpp"), "map_events.cpp: RoomsOf")


if __name__ == "__main__":
    unittest.main()
