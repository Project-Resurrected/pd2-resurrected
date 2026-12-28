"""#3782: item texts that named a number the code does not use."""
import json
import re
import unittest
from pathlib import Path

import data_tables

ROOT = Path(__file__).resolve().parents[2]


class ItemTexts(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)

    def texts(self, key):
        for folder in ("strings", "strings-legacy"):
            for name in ("item-modifiers", "skills"):
                path = ROOT / f"files/data/local/lng/{folder}/{name}.json"
                for entry in json.loads(path.read_text("utf-8-sig")):
                    if entry["Key"] == key:
                        yield from (v for k, v in entry.items() if k not in ("id", "Key"))

    def test_the_charge_and_life_steal_lines_print_their_value(self):
        stats = {r["Stat"]: r for r in data_tables.rows("itemstatcost")}
        for stat in ("item_replenish_charges", "lifedrain_percentcap"):
            self.assertEqual(stats[stat]["descfunc"], "19", stat)
            texts = list(self.texts(stats[stat]["descstrpos"]))
            self.assertEqual(len(texts), 26, stat)
            self.assertTrue(all(t.count("%d") == 1 for t in texts), stat)

    def test_the_fortify_orb_names_the_damage_the_monsters_get(self):
        code = (ROOT / "plugin/core-events/maps/native_stats.cpp").read_text("utf-8")
        damage = re.search(r"\{MaxHpPercent, 100\}, \{25, (\d+)\}", code).group(1)
        for text in self.texts("fortDesc"):
            self.assertIn(f"Monsters deal +{damage}% damage\n", text)


if __name__ == "__main__":
    unittest.main()
