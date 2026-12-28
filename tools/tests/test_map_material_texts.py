"""#4000: the text of a cube material names the maps its recipe takes. PD2's op 30 rows refuse a normal map (and an ear a
unique one), but the texts said "a map"."""
import json
import re
import unittest
from pathlib import Path

import data_tables

ROOT = Path(__file__).resolve().parents[2]
QUALITIES = {"nor": "Normal Map", "rar": "Rare Map", "uni": "Unique Map"}


class MapMaterialTexts(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        self.refused = {}  # material code -> the map qualities its op 30 rows refuse
        for r in data_tables.rows("cubemain"):
            if r["enabled"] != "1" or r["op"] != "30":
                continue
            first, material = (r[f"input {i}"].strip('"').split(",") for i in (1, 2))
            if len(first) > 1 and re.fullmatch(r"map|t\dme", first[0]):  # without a quality it blocks gems on any map
                self.refused.setdefault(material[0], set()).update(first[1:])

    def test_every_material_that_refuses_a_map_names_the_maps_it_takes(self):
        misc = {r["code"]: r for r in data_tables.rows("misc")}
        ears = {f"ive{c}" for c in "abdenpsz"} & set(misc)
        self.assertEqual(set(self.refused), ears | {"std", "iwss", "wss"})
        for folder in ("strings", "strings-legacy"):
            path = ROOT / f"files/data/local/lng/{folder}/item-modifiers.json"
            texts = {e["Key"]: e for e in json.loads(path.read_text("utf-8-sig"))}
            for code, refused in self.refused.items():
                self.assertIn("nor", refused, code)
                entry = texts[misc[code]["spelldescstr"]]
                for lang in set(entry) - {"id", "Key"}:
                    line = next(x for x in entry[lang].split("\n") if x.startswith("Cube with"))
                    with self.subTest(folder=folder, code=code, lang=lang):
                        self.assertNotIn("Cube with a map", line)
                        self.assertIn(QUALITIES["rar"], line)
                        for quality in refused:
                            self.assertNotIn(QUALITIES[quality], line)

    def test_only_the_standard_names_a_unique_map(self):
        # A material changes a unique map (`t5m`) only through a row that takes any `map` or `t5me` and gives it a mod to
        # see; the Worldstone Shard's any-map row rolls a hidden number, and its outcome rows are for the other tiers
        takes = set()
        for r in data_tables.rows("cubemain"):
            first, material = (r[f"input {i}"].strip('"').split(",")[0] for i in (1, 2))
            shown = {r[f"mod {i}"] for i in range(1, 6)} - {"", "corruptnum"}
            if r["enabled"] == "1" and r["op"] != "30" and first in ("map", "t5me") and shown:
                takes.add(material)
        takes = {m for m in takes if "uni" not in self.refused.get(m, {"uni"})}
        self.assertEqual(takes, {"std"})
        path = ROOT / "files/data/local/lng/strings/item-modifiers.json"
        texts = {e["Key"]: e["enUS"] for e in json.loads(path.read_text("utf-8-sig"))}
        named = {code for code in self.refused if QUALITIES["uni"] in texts[f"{code}Desc"]}
        self.assertEqual(named, takes)


if __name__ == "__main__":
    unittest.main()
