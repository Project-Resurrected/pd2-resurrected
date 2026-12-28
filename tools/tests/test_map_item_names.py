"""#3848: a map item is named after the level it opens (misc `len` holds the level's id)."""
import json
import re
import unittest

import data_tables

NOT_THE_LEVEL = {"m34"}  # Warlord of Blood Map: named after its boss, as in PD2


def plain(name):
    """Without "The", case and punctuation: "Ruins of Viz'jun" is "Ruins of Viz-Jun"."""
    return re.sub(r"[^a-z]", "", re.sub(r"^the ", "", name.lower()))


class MapItemNames(unittest.TestCase):
    def test_name_is_the_levels_name(self):
        data_tables.need(self)
        levels = {r["Id"]: r for r in data_tables.rows("levels")}
        maps = [r for r in data_tables.rows("misc") if re.fullmatch(r"m\d\d", r["code"]) and r["code"] not in NOT_THE_LEVEL]
        self.assertEqual(len(maps), 39)
        for folder in ("strings", "strings-legacy"):
            names = {}
            for file in ("levels", "item-names"):
                path = data_tables.DATA / f"local/lng/{folder}/{file}.json"
                names.update((e["Key"], e["enUS"]) for e in json.loads(path.read_text(encoding="utf-8-sig")))
            for row in maps:
                level = names[levels[row["len"]]["LevelName"]]
                self.assertEqual(plain(names[row["namestr"]]), plain(f"{level} Map"), (folder, row["code"]))


if __name__ == "__main__":
    unittest.main()
