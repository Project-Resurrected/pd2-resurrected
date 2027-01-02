"""Magic maps as in PD2 (#4046): the table, config and text facts the feature rests on."""
import json
import re
import tomllib
import unittest

import data_tables

MAP_TYPES = {"map", "cmap", "t1m", "t2m", "t3m", "t4m", "t5m", "t1me", "t2me", "t3me", "t4me", "t5me"}


class MagicMapTests(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)

    def test_the_stack_rule_asks_for_the_row_named_map(self):
        source = (data_tables.ROOT / "plugin/core-rules/item/map_items.cpp").read_text("utf-8")
        row = int(re.search(r"\bItemTypeAllMaps = (\d+);", source).group(1))
        codes = [r["Code"] for r in data_tables.rows("itemtypes") if r["ItemType"] != "Expansion"]
        self.assertEqual(codes[row], "map")

    def test_no_map_type_forces_magic_or_normal(self):
        for r in data_tables.rows("itemtypes"):
            if r["Code"] in MAP_TYPES:
                self.assertNotEqual(r["Magic"], "1", r["Code"])
                self.assertNotEqual(r["Normal"], "1", r["Code"])

    def test_a_magic_map_gets_a_prefix_and_a_suffix_at_every_item_level(self):
        config = tomllib.loads((data_tables.ROOT / "companions/config/ruffneckk-progressive-affixes.toml").read_text("utf-8"))
        first = next(c for c in config["magic"]["categories"] if {"map", "*"} & set(c["item_types"]))
        self.assertEqual(first["item_types"], ["map"])  # the first match wins, so it stands before "*"
        self.assertEqual(first["steps"], [{"minimum_item_level": 1, "minimum_affixes": 2}])

    def test_tier_1_to_3_maps_have_pd2s_level(self):  # the quality roll compares it with the drop's item level
        level = {r["code"]: r["level"] for r in data_tables.rows("misc") if re.fullmatch(r"m\d\d", r["code"])}
        self.assertEqual({c for c, v in level.items() if v == "60"}, {f"m{n:02}" for n in range(1, 30)})

    def test_no_map_affix_is_gated_by_affix_level(self):  # a map's affix level moves with its misc level
        for table in ("magicprefix", "magicsuffix"):
            for r in data_tables.rows(table):
                if any(r.get(f"itype{n}") in MAP_TYPES for n in range(1, 8)):
                    self.assertEqual((r["level"], r["maxlevel"]), ("1", ""), f"{table} {r['Name']}")

    def test_the_orb_texts_name_magic_maps(self):
        for folder in ("strings", "strings-legacy"):
            path = data_tables.DATA / f"local/lng/{folder}/item-modifiers.json"
            shown = {e["Key"]: e["enUS"] for e in json.loads(path.read_text("utf-8-sig"))}
            for key in ("immaDesc", "irmaDesc", "scouDesc", "upmaDesc", "urmaDesc"):
                self.assertIn("\u00ffc3Magic Map\u00ffc0", shown[key], f"{folder} {key}")


if __name__ == "__main__":
    unittest.main()
