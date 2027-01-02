"""pd2_strings on synthetic fixtures: a hand-built .tbl and a fake D2R string folder (needs d2rAI-toolkit's modkit)."""
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import data_tables
import pd2_strings  # noqa: E402

try:
    _, mkstrings = pd2_strings.modkit()
except ValueError as e:  # no d2rAI-toolkit found (a machine without the private toolkit)
    raise unittest.SkipTest(f"no toolkit: {e}")


def tbl(entries: list[tuple[str, str, int, int]]) -> bytes:
    """A classic .tbl: entries are (key, text, hash value, hash slot); listed in order, table size 8."""
    n, size, head = len(entries), 8, 21
    pool_at = head + 2 * n + 17 * size
    slots, pool = [bytes(17)] * size, b""
    for i, (k, v, hv, slot) in enumerate(entries):
        ko = pool_at + len(pool)
        pool += k.encode() + b"\0"
        vo = pool_at + len(pool)
        pool += v.encode() + b"\0"
        slots[slot] = struct.pack("<BHIIIH", 1, i, hv, ko, vo, len(v) + 1)
    return (struct.pack("<HHIBIII", 0, n, size, 0, pool_at, 1, pool_at + len(pool))
            + struct.pack(f"<{n}H", *(s for *_, s in entries)) + b"".join(slots) + pool)


def record(sid, key, text):
    return {"id": sid, "Key": key, **{lang: text for lang in mkstrings.LANGS}}


class StringsTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        files = {
            "strings/skills.json": [record(10, "skillld1", "line one\nline two")],
            "strings/item-runes.json": [record(11, "r08", "Ral Rune"), record(12, "Runeword171", "Hysteria"),
                                        record(50003 + 0x10000, "big", "x")],
            "strings/item-modifiers.json": [record(13, "ModStr", "%d%% Strike")],
            "strings-legacy/skills.json": [record(10, "skillld1", "line one\nline two")],
        }
        for rel, rows in files.items():
            p = self.root / "d2r/data/local/lng" / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text("﻿" + json.dumps(rows), "utf-8")
        self.pd2 = {"skillld1": "bottom\ntop", "r08": "ÿc8Ral Runeÿc/","Runeword171": "Dominion",
                    "NewSkill": "b\na", "NewAffix": "of Wit", "ModStr": "Chance of Strike"}

    def tearDown(self):
        self.tmp.cleanup()

    def strings(self):
        return mkstrings.Strings(pd2_strings.DataRoot(self.root / "d2r" / "data"))

    def built(self, rel):
        return {e["Key"]: e for e in json.loads((self.root / "out" / "data/local/lng" / rel).read_text("utf-8-sig"))}

    def test_read_tbl_resolves_repeats_by_hash_probe(self):
        # "k" listed first at slot 3, again at slot 1; both hash to slot 1, so the probe meets the second first
        data = tbl([("k", "far", 9, 3), ("k", "near", 9, 1), ("other", "o", 2, 2)])
        self.assertEqual(pd2_strings.read_tbl(data), {"k": "near", "other": "o"})

    def test_build_overrides_adds_and_renames(self):
        cfg = {"overrides": ["skillld1", "r08"], "renames": {"Runeword171PD2": "Runeword171"},
               "ids": {"Runeword171PD2": [50000, "item-runes.json"], "NewSkill": [50001, "skills.json"]}}
        pd2_strings.build(cfg, self.pd2, self.strings(), self.root / "out")
        skills, legacy, runes = (self.built(r) for r in ("strings/skills.json", "strings-legacy/skills.json",
                                                         "strings/item-runes.json"))
        self.assertEqual(skills["skillld1"]["enUS"], "top\nbottom")  # flipped, enUS only
        self.assertEqual(skills["skillld1"]["deDE"], "line one\nline two")
        self.assertEqual(legacy["skillld1"]["enUS"], "top\nbottom")
        self.assertEqual(skills["NewSkill"]["id"], 50001)
        self.assertEqual({skills["NewSkill"][la] for la in mkstrings.LANGS}, {"a\nb"})
        self.assertEqual(legacy["NewSkill"]["id"], 50001)
        self.assertEqual(runes["r08"]["enUS"], "ÿc8Ral Rune")  # the trailing ÿc/ dropped
        self.assertEqual(runes["Runeword171"]["enUS"], "Hysteria")
        self.assertEqual(runes["Runeword171PD2"]["enUS"], "Dominion")
        self.assertFalse((self.root / "out/data/local/lng/strings-legacy/item-runes.json").exists())

    def test_build_writes_the_mods_own_texts(self):
        cfg = {"overrides": [], "texts": {"OwnLine": "Own: %d per second"}, "ids": {"OwnLine": [50000, "skills.json"]}}
        pd2_strings.build(cfg, self.pd2, self.strings(), self.root / "out")
        self.assertEqual({self.built("strings/skills.json")["OwnLine"][la] for la in mkstrings.LANGS},
                         {"Own: %d per second"})

    def test_build_writes_level_entries(self):
        # a PD2-only level's banner: "Entering " and its LevelName text, PD2's or else D2R's in each language
        cfg = {"overrides": [], "entries": {"EnteringNewAffix": "NewAffix", "EnteringRal": "r08"},
               "ids": {"EnteringNewAffix": [50000, "item-runes.json"], "EnteringRal": [50001, "item-runes.json"]}}
        pd2 = {k: v for k, v in self.pd2.items() if k != "r08"}
        pd2_strings.build(cfg, pd2, self.strings(), self.root / "out")
        runes = self.built("strings/item-runes.json")
        self.assertEqual({runes["EnteringNewAffix"][la] for la in mkstrings.LANGS}, {"Entering of Wit"})
        self.assertEqual(runes["EnteringRal"]["deDE"], "Entering Ral Rune")
        with self.assertRaisesRegex(ValueError, "neither game has key 'Gone'"):
            pd2_strings.build({**cfg, "entries": {"EnteringNewAffix": "Gone", "EnteringRal": "r08"}}, pd2,
                              self.strings(), self.root / "out")

    def test_palace_cellar_waypoint_resolves_in_both_string_sets(self):
        data_tables.need(self)
        waypoint = next(row for row in data_tables.rows("levels") if row["Waypoint"] == "15")
        self.assertEqual(waypoint["Id"], "52")
        for directory in ("strings", "strings-legacy"):
            with self.subTest(directory=directory):
                path = data_tables.DATA / "local/lng" / directory / "levels.json"
                strings = {row["Key"]: row["enUS"] for row in json.loads(path.read_text("utf-8-sig"))}
                self.assertEqual(strings[waypoint["LevelName"]], "Palace Cellar Level 1")

    def test_no_name_misses_its_text_by_a_stray_space(self):
        # D2R matches a text key exactly: a name with a space too many reads "Missing string"
        data_tables.need(self)
        cells = {"levels": ("LevelName", "LevelWarp", "LevelEntry"), "setitems": ("index",), "sets": ("name",),
                 "uniqueitems": ("index",), "runes": ("Name",), "magicprefix": ("Name",), "magicsuffix": ("Name",),
                 "rareprefix": ("name",), "raresuffix": ("name",), "monstats": ("NameStr", "DescStr"),
                 "superuniques": ("Name",), "weapons": ("namestr",), "armor": ("namestr",), "misc": ("namestr",),
                 "skilldesc": ("str name", "str short", "str long", "str alt")}
        for directory in ("strings", "strings-legacy"):
            keys = {row["Key"] for path in (data_tables.DATA / "local/lng" / directory).glob("*.json")
                    for row in json.loads(path.read_text("utf-8-sig"))}
            self.assertIn("Immortal King's Soul Cage", keys)
            for table, columns in cells.items():
                with self.subTest(directory=directory, table=table):
                    names = [row[column] for row in data_tables.rows(table) for column in columns]
                    self.assertEqual([n for n in names if n not in keys and n.strip() in keys], [])

    def test_level_entry_falls_back_to_the_mods_own_text(self):
        # a level the mod adds: neither game has the LevelName key, the merge's own text does
        cfg = {"overrides": [], "texts": {"NewLevel": "New Level"}, "entries": {"EnteringNewLevel": "NewLevel"},
               "ids": {"NewLevel": [50000, "item-runes.json"], "EnteringNewLevel": [50001, "item-runes.json"]}}
        pd2_strings.build(cfg, self.pd2, self.strings(), self.root / "out")
        self.assertEqual({self.built("strings/item-runes.json")["EnteringNewLevel"][la] for la in mkstrings.LANGS},
                         {"Entering New Level"})

    def test_build_refuses_unsafe_data(self):
        base = {"overrides": [], "ids": {}}
        for change, msg in [({"ids": {"r08": [50000, "ui.json"]}}, "D2R now has key"),
                            ({"ids": {"NewAffix": [50003, "ui.json"]}}, "used by D2R"),  # low 16 bits of "big"
                            ({"ids": {"NewAffix": [70000, "ui.json"]}}, "above 65535"),
                            ({"ids": {"Gone": [50000, "ui.json"]}}, "PD2 has no key"),
                            ({"overrides": ["ModStr"]}, "placeholders")]:
            with self.subTest(msg), self.assertRaisesRegex(ValueError, msg):
                pd2_strings.build({**base, **change}, self.pd2, self.strings(), self.root / "out")
        pd2_strings.build({"overrides": ["ModStr"], "literal_percent": ["ModStr"], "ids": {}}, self.pd2,
                          self.strings(), self.root / "out")

    def test_plain_copies_drop_format_codes(self):
        self.assertEqual(pd2_strings.plain("%+d%% Deadly Strike"), "Deadly Strike")
        self.assertEqual(pd2_strings.plain("Cold Absorb %+d%%"), "Cold Absorb")
        self.assertEqual(pd2_strings.plain("+%d magic damage"), "magic damage")
        # nothing that held the number in another language stays behind
        self.assertEqual(pd2_strings.plain("命中率（%+d）"), "命中率")
        self.assertEqual(pd2_strings.plain("Absorption du Feu\u00a0: %+d%%"), "Absorption du Feu")
        self.assertEqual(pd2_strings.plain("Défense augmentée de %+d%%"), "Défense augmentée")
        pd2_strings.pd2_port.PLAIN_STRINGS["ModStr"] = "ModStrMap"  # D2R's "%d%% Strike"; PD2 has its own text
        pd2_strings.pd2_port.PLAIN_STRINGS["skillld1"] = "skillld1Map"
        self.addCleanup(lambda: [pd2_strings.pd2_port.PLAIN_STRINGS.pop(k) for k in ("ModStr", "skillld1")])
        pd2 = {k: v for k, v in self.pd2.items() if k != "ModStr"}
        cfg = {"overrides": [], "ids": {"ModStrMap": [50000, "item-modifiers.json"]}}
        pd2_strings.build(cfg, pd2, self.strings(), self.root / "out")
        built = self.built("strings/item-modifiers.json")
        self.assertEqual(built["ModStr"]["enUS"], "%d%% Strike")  # D2R's own key is untouched
        self.assertEqual(built["ModStrMap"]["deDE"], "Strike")
        pd2_strings.build(cfg, self.pd2, self.strings(), self.root / "out")
        built = self.built("strings/item-modifiers.json")["ModStrMap"]
        self.assertEqual((built["enUS"], built["deDE"]), ("Chance of Strike", "Strike"))  # PD2's text is English only

    def test_cut_keys_are_skipped_and_checked(self):
        cfg = {"overrides": [], "texts": {"Gone": "x", "Kept": "y"}, "cut": ["Gone"],
               "ids": {"Gone": [50000, "skills.json"], "Kept": [50001, "skills.json"]}}
        pd2_strings.build(cfg, self.pd2, self.strings(), self.root / "out")
        self.assertEqual(sorted(set(self.built("strings/skills.json")) & {"Gone", "Kept"}), ["Kept"])
        excel = self.root / "excel"
        excel.mkdir()
        (excel / "levels.txt").write_bytes(b"Name\tLevelName\r\nA\tOther\r\n")
        pd2_strings.check_cut(cfg, excel)
        with self.assertRaisesRegex(ValueError, "not in ids"):
            pd2_strings.check_cut({**cfg, "cut": ["Typo"]}, excel)
        (excel / "levels.txt").write_bytes(b"Name\tLevelName\r\nA\tGone\r\n")
        with self.assertRaisesRegex(ValueError, "a table names"):
            pd2_strings.check_cut(cfg, excel)

    def test_stat_strings_check_refuses_format_codes_after_the_value(self):
        excel, lng = self.root / "excel", self.root / "out/data/local/lng"
        excel.mkdir()
        (excel / "itemstatcost.txt").write_bytes(b"Stat\tdescfunc\tdescstr2\r\nmap_mon_x\t7\tModStr\r\nother\t1\tModStr\r\n")
        with self.assertRaisesRegex(ValueError, r"map_mon_x \(ModStr\)"):
            pd2_strings.check_stat_strings(excel, lng, self.root / "d2r/data/local/lng")
        (excel / "itemstatcost.txt").write_bytes(b"Stat\tdescfunc\tdescstr2\r\nother\t1\tModStr\r\n")
        pd2_strings.check_stat_strings(excel, lng, self.root / "d2r/data/local/lng")

    def test_assign_numbers_referenced_new_keys_by_column(self):
        excel = self.root / "excel"
        excel.mkdir()
        (excel / "skilldesc.txt").write_bytes(b"skilldesc\tstr long\t*comment\r\nx\tskillld1\tNewAffix\r\n"
                                              b"y\tNewSkill\t\r\n")
        (excel / "magicsuffix.txt").write_bytes(b"Name\tcode\r\nNewAffix\tr08\r\n")
        cfg = {"overrides": [], "renames": {"Runeword171PD2": "Runeword171"}, "ids": {"Old": [50002, "ui.json"]}}
        (excel / "runes.txt").write_bytes(b"Name\r\nRuneword171\r\n")
        added = pd2_strings.assign(cfg, self.pd2, excel, self.strings())
        self.assertEqual(added, ["Runeword171PD2", "NewAffix", "NewSkill"])
        self.assertEqual(cfg["ids"]["Runeword171PD2"], [50004, "item-runes.json"])  # 50003 is "big"'s low 16 bits
        self.assertEqual(cfg["ids"]["NewSkill"], [50006, "skills.json"])  # column str long holds skillld1
        self.assertEqual(cfg["ids"]["NewAffix"][1], "item-runes.json")  # no other Name cell in magicsuffix; runes.Name holds Runeword171
        self.assertEqual(json.loads(pd2_strings.dump(cfg)), cfg)
        self.assertEqual(pd2_strings.assign(cfg, self.pd2, excel, self.strings()), [])

    def test_assign_adds_the_merged_levels_entry_keys(self):
        excel = self.root / "excel"
        excel.mkdir()
        levels = self.root / "levels.txt"  # the merged table: D2R's key, a PD2 key, a new key, a row with none
        rows = [["Name", "LevelName", "LevelEntry"], ["A", "r08", "r08"], ["B", "NewSkill", "NewSkill"],
                ["C", "NewAffix", "EnteringNewAffix"], ["D", "NewAffix", ""]]
        levels.write_bytes("".join("\t".join(r) + "\r\n" for r in rows).encode())
        cfg = {"overrides": [], "ids": {}}
        self.assertEqual(pd2_strings.assign(cfg, self.pd2, excel, self.strings(), levels), ["EnteringNewAffix"])
        self.assertEqual(cfg["entries"], {"EnteringNewAffix": "NewAffix"})
        self.assertEqual(json.loads(pd2_strings.dump(cfg)), cfg)
        self.assertEqual(pd2_strings.assign(cfg, self.pd2, excel, self.strings(), levels), [])


if __name__ == "__main__":
    unittest.main()
